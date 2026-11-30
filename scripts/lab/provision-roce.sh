#!/usr/bin/env bash
#
# provision-roce.sh - boot TWO throwaway Fedora KVM guests joined by a private
# point-to-point link, for the soft-RoCE (software RDMA) demo in the cross-host
# RDMA appendix. Like the other lab scripts this runs qemu directly as this user:
# no libvirt, no sudo on the host, no host change.
#
#   export LAB_PREFIX=lowlat
#   ./provision-roce.sh
#
# Why this is a *software* RoCE demo, not real RDMA: real RDMA needs an RDMA NIC
# with SR-IOV and a lossless fabric, none of which exist on this one laptop. The
# rxe (soft-RoCE) driver runs the RDMA verbs entirely in the guest kernel over an
# ordinary Ethernet link, so it proves the one-sided RDMA_WRITE flow works end to
# end. Its latency is a kernel-software artifact and is never reported as an RDMA
# number (see examples/13-rdma-remote-memory and the appendix).
#
# The private link is a qemu -netdev socket point-to-point pipe between the two
# guests' second NICs (guest A listens on host loopback, guest B connects). No
# bridge, no tap, no host network change. The first NIC stays SLIRP user-net for
# ssh and for the dnf installs cloud-init runs.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"

LAB_PREFIX="${LAB_PREFIX:-lowlat}"
VCPUS="${VCPUS:-2}"
RAM_MB="${RAM_MB:-2048}"
DISK_GB="${DISK_GB:-20}"
FEDORA_VER="${FEDORA_VER:-44}"
BASE_URL="https://download.fedoraproject.org/pub/fedora/linux/releases/${FEDORA_VER}/Cloud/x86_64/images"
BASE_IMG="${BASE_IMG:-Fedora-Cloud-Base-Generic-${FEDORA_VER}-1.7.x86_64.qcow2}"
CACHE_DIR="${LAB_CACHE:-$HOME/${LAB_PREFIX}-lab}"
LAB_KEY="${LAB_KEY:-$CACHE_DIR/lab_key}"
SSH_PUBKEY="${SSH_PUBKEY:-$LAB_KEY.pub}"

PORT_A="${PORT_A:-2222}"; PORT_B="${PORT_B:-2223}"
LINK_PORT="${LINK_PORT:-12345}"   # host-loopback TCP port carrying the guest<->guest L2 link
# Explicit, distinct MACs on each guest's private-link NIC. Without them qemu gives
# every NIC the same default 52:54:00:12:34:57, so both guests' link NICs collide
# on the shared L2 segment and soft-RoCE fails (identical GIDs, no CM). The
# 52:54:00 OUI is qemu's own constant, not this host's NIC (validate.py exempts it).
MAC_A="${MAC_A:-52:54:00:00:77:01}"; MAC_B="${MAC_B:-52:54:00:00:77:02}"

RED=$'\033[0;31m'; GRN=$'\033[0;32m'; CYN=$'\033[0;36m'; YLW=$'\033[1;33m'; RST=$'\033[0m'
step() { echo "${CYN}== $*${RST}"; }
ok()   { echo "${GRN}OK $*${RST}"; }
warn() { echo "${YLW}!! $*${RST}"; }
die()  { echo "${RED}xx $*${RST}" >&2; exit 1; }

command -v qemu-system-x86_64 >/dev/null || die "qemu-system-x86_64 not found"
command -v qemu-img >/dev/null || die "qemu-img not found"
command -v cloud-localds >/dev/null || die "cloud-localds not found (dnf install cloud-utils)"
[[ -r /dev/kvm && -w /dev/kvm ]] || die "/dev/kvm not accessible"

mkdir -p "$CACHE_DIR"
if [[ "$SSH_PUBKEY" == "$LAB_KEY.pub" && ! -f "$LAB_KEY" ]]; then
  step "generating dedicated lab ssh key: $LAB_KEY"
  ssh-keygen -t ed25519 -N '' -C "${LAB_PREFIX}-lab" -f "$LAB_KEY" >/dev/null
fi
[[ -f "$SSH_PUBKEY" ]] || die "no SSH public key at $SSH_PUBKEY"

step "ensuring Fedora ${FEDORA_VER} Cloud Base image is cached"
if [[ ! -f "$CACHE_DIR/$BASE_IMG" ]]; then
  warn "downloading $BASE_IMG"
  curl -fL --retry 3 -o "$CACHE_DIR/$BASE_IMG" "$BASE_URL/$BASE_IMG"
fi
ok "base image present: $CACHE_DIR/$BASE_IMG"

PUBKEY_CONTENT="$(cat "$SSH_PUBKEY")"

boot_guest() {  # name port socketmode mac
  local name="$1" port="$2" smode="$3" mac="$4"
  local overlay="$CACHE_DIR/${name}.qcow2" seed="$CACHE_DIR/${name}-seed.img"
  local console="$CACHE_DIR/${name}-console.log" qmp="$CACHE_DIR/${name}-qmp.sock"
  local pid="$CACHE_DIR/${name}.pid"

  if [[ -f "$pid" ]] && kill -0 "$(cat "$pid" 2>/dev/null)" 2>/dev/null; then
    die "a qemu for '$name' is already running (pid $(cat "$pid")) - run ./pair-down.sh first"
  fi
  rm -f "$overlay" "$seed" "$qmp" "$pid"
  qemu-img create -f qcow2 -F qcow2 -b "$CACHE_DIR/$BASE_IMG" "$overlay" "${DISK_GB}G" >/dev/null

  # cloud-init installs the RDMA userspace + the rxe kernel module (which lives in
  # kernel-modules-extra, pinned to the running kernel) + a compiler, so the demo
  # builds and runs in-guest. The install is isolated with || true and its result
  # probed into /var/log/lab-ready, so a transient mirror failure surfaces as
  # INCOMPLETE instead of a silently broken guest (same pattern as Chapter 10).
  local userdata="$CACHE_DIR/${name}-user-data" metadata="$CACHE_DIR/${name}-meta-data"
  cat > "$userdata" <<EOF
#cloud-config
hostname: ${name}
users:
  - name: fedora
    sudo: ALL=(ALL) NOPASSWD:ALL
    groups: [wheel]
    shell: /bin/bash
    lock_passwd: true
    ssh_authorized_keys:
      - ${PUBKEY_CONTENT}
growpart:
  mode: auto
  devices: ['/']
package_update: true
runcmd:
  - [ bash, -c, "dnf -y install rdma-core librdmacm-utils libibverbs-utils libibverbs-devel librdmacm-devel gcc kernel-modules-extra-\$(uname -r) >>/var/log/lab-rdma-install.log 2>&1 || true" ]
  - [ bash, -c, "umask 022; : > /var/log/lab-ready; if modprobe rdma_rxe 2>/dev/null && command -v rping >/dev/null 2>&1 && command -v gcc >/dev/null 2>&1; then echo 'rdma: present (rxe + rping + gcc)' >> /var/log/lab-ready; echo 'lab-ready: READY' >> /var/log/lab-ready; else echo 'rdma: INCOMPLETE (see /var/log/lab-rdma-install.log)' >> /var/log/lab-ready; echo 'lab-ready: INCOMPLETE' >> /var/log/lab-ready; fi" ]
EOF
  printf 'instance-id: %s\nlocal-hostname: %s\n' "$name" "$name" > "$metadata"
  cloud-localds "$seed" "$userdata" "$metadata"

  local netdev="user,model=virtio-net-pci,hostfwd=tcp:127.0.0.1:${port}-:22"
  local linkdev
  if [[ "$smode" == listen ]]; then linkdev="socket,id=roce,listen=127.0.0.1:${LINK_PORT}"
  else linkdev="socket,id=roce,connect=127.0.0.1:${LINK_PORT}"; fi
  local qmp_arg="unix:${qmp},server=on,wait=off"

  : > "$console"
  qemu-system-x86_64 \
    -name "$name" \
    -machine q35,accel=kvm \
    -cpu host \
    -smp "$VCPUS" \
    -m "$RAM_MB" \
    -drive file="$overlay",if=virtio,format=qcow2 \
    -drive file="$seed",media=cdrom \
    -nic "$netdev" \
    -netdev "$linkdev" \
    -device virtio-net-pci,netdev=roce,mac="$mac" \
    -display none \
    -serial file:"$console" \
    -qmp "$qmp_arg" \
    -pidfile "$pid" \
    -daemonize

  ssh-keygen -q -f "$CACHE_DIR/known_hosts" -R "[127.0.0.1]:${port}" >/dev/null 2>&1 || true
  ok "guest $name booting (pid $(cat "$pid" 2>/dev/null)), ssh 127.0.0.1:${port}, link=${smode}"
}

step "booting RoCE guest pair ($VCPUS vCPU / ${RAM_MB}MB each), private socket link"
# Guest A listens, guest B connects; qemu relays L2 frames between the two NICs.
boot_guest "${LAB_PREFIX}-a" "$PORT_A" listen  "$MAC_A"
boot_guest "${LAB_PREFIX}-b" "$PORT_B" connect "$MAC_B"
echo
echo "Wait for both guests (cloud-init installs rdma-core; expect 'lab-ready: READY'):"
echo "    ./pair-ssh.sh a --wait && ./pair-ssh.sh a cat /var/log/lab-ready"
echo "Then run the demo from examples/13-rdma-remote-memory/demo.sh run"
