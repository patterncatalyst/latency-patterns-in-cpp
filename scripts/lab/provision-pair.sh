#!/usr/bin/env bash
#
# provision-pair.sh - boot TWO throwaway Fedora KVM guests that share one
# ivshmem-plain PCI device, for the inter-VM IPC appendix. Like provision-vm.sh
# (Chapter 10) this runs qemu-system-x86_64 DIRECTLY as this user, no libvirt,
# no sudo, no host change.
#
#   export LAB_PREFIX=lowlat
#   ./provision-pair.sh
#
# What the pair gets, beyond the single-guest lab:
#   - A shared inter-VM memory region: one memory-backend-file on /dev/shm
#     (tmpfs) exposed to BOTH guests as an ivshmem-plain PCI device. Each guest
#     mmaps its BAR2 (/sys/bus/pci/devices/*/resource2, vendor 0x1af4 device
#     0x1110) and reads/writes the exact same physical pages. No HugePages, no
#     host kernel change: tmpfs on /dev/shm is world-writable here.
#   - A virtio-vsock device per guest (distinct guest CIDs), so a guest can open
#     an AF_VSOCK socket to the host (CID 2) with no network interface.
#   - The usual per-guest ssh hostfwd on host loopback (guest A 2222, B 2223).
#
# Still throwaway, still unprivileged. /dev/kvm and /dev/vhost-vsock are
# world-accessible here (0666). See references/vm-lab.md and provision-vm.sh.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"

# ---- Config -----------------------------------------------------------------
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

# Shared inter-VM memory region (tmpfs-backed), and its size.
SHM_PATH="${SHM_PATH:-/dev/shm/${LAB_PREFIX}-ivshmem}"
SHM_SIZE_MB="${SHM_SIZE_MB:-16}"

# Per-guest ssh ports and vsock CIDs (3 and up; 0-2 are reserved).
PORT_A="${PORT_A:-2222}"; PORT_B="${PORT_B:-2223}"
CID_A="${CID_A:-3}";      CID_B="${CID_B:-4}"

RED=$'\033[0;31m'; GRN=$'\033[0;32m'; CYN=$'\033[0;36m'; YLW=$'\033[1;33m'; RST=$'\033[0m'
step() { echo "${CYN}== $*${RST}"; }
ok()   { echo "${GRN}OK $*${RST}"; }
warn() { echo "${YLW}!! $*${RST}"; }
die()  { echo "${RED}xx $*${RST}" >&2; exit 1; }

# ---- Pre-flight -------------------------------------------------------------
command -v qemu-system-x86_64 >/dev/null || die "qemu-system-x86_64 not found"
command -v qemu-img >/dev/null || die "qemu-img not found"
command -v cloud-localds >/dev/null || die "cloud-localds not found (dnf install cloud-utils)"
[[ -r /dev/kvm && -w /dev/kvm ]] || die "/dev/kvm not accessible"
[[ -r /dev/vhost-vsock && -w /dev/vhost-vsock ]] || die "/dev/vhost-vsock not accessible"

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

# ---- Shared ivshmem backing file (tmpfs) ------------------------------------
# One file, both guests map it. Created at the exact size both guests declare.
step "creating ${SHM_SIZE_MB}M shared ivshmem region at $SHM_PATH"
truncate -s "${SHM_SIZE_MB}M" "$SHM_PATH"
ok "shared region: $SHM_PATH"

PUBKEY_CONTENT="$(cat "$SSH_PUBKEY")"

boot_guest() {  # name port cid
  local name="$1" port="$2" cid="$3"
  local overlay="$CACHE_DIR/${name}.qcow2" seed="$CACHE_DIR/${name}-seed.img"
  local console="$CACHE_DIR/${name}-console.log" qmp="$CACHE_DIR/${name}-qmp.sock"
  local pid="$CACHE_DIR/${name}.pid"

  if [[ -f "$pid" ]] && kill -0 "$(cat "$pid" 2>/dev/null)" 2>/dev/null; then
    die "a qemu for '$name' is already running (pid $(cat "$pid")) - run ./pair-down.sh first"
  fi
  rm -f "$overlay" "$seed" "$qmp" "$pid"
  qemu-img create -f qcow2 -F qcow2 -b "$CACHE_DIR/$BASE_IMG" "$overlay" "${DISK_GB}G" >/dev/null

  # Minimal, fast cloud-config: ssh key only. The static ipc_bench binary is
  # shipped in by demo.sh; the guest needs no build toolchain and no extra
  # package (AF_VSOCK and the ivshmem BAR mmap are both in the stock kernel).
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
EOF
  printf 'instance-id: %s\nlocal-hostname: %s\n' "$name" "$name" > "$metadata"
  cloud-localds "$seed" "$userdata" "$metadata"

  # Build the multi-field qemu args as single strings (keeps shellcheck happy and
  # avoids the "A"B"C" quoting ambiguity on comma-separated option values).
  local netdev="user,model=virtio-net-pci,hostfwd=tcp:127.0.0.1:${port}-:22"
  local ivshmem_obj="memory-backend-file,id=ivshmem,mem-path=${SHM_PATH},size=${SHM_SIZE_MB}M,share=on"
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
    -object "$ivshmem_obj" \
    -device ivshmem-plain,memdev=ivshmem \
    -device vhost-vsock-pci,guest-cid="$cid" \
    -display none \
    -serial file:"$console" \
    -qmp "$qmp_arg" \
    -pidfile "$pid" \
    -daemonize

  ssh-keygen -q -f "$CACHE_DIR/known_hosts" -R "[127.0.0.1]:${port}" >/dev/null 2>&1 || true
  ok "guest $name booting (pid $(cat "$pid" 2>/dev/null)), ssh 127.0.0.1:${port}, vsock cid ${cid}"
}

step "booting guest pair ($VCPUS vCPU / ${RAM_MB}MB each), shared ivshmem + vsock"
boot_guest "${LAB_PREFIX}-a" "$PORT_A" "$CID_A"
boot_guest "${LAB_PREFIX}-b" "$PORT_B" "$CID_B"
echo
echo "Watch them come up:"
echo "    tail -f $CACHE_DIR/${LAB_PREFIX}-a-console.log"
echo "Wait for ssh on both, then run the benchmark via the example's demo.sh:"
echo "    ./pair-ssh.sh a --wait && ./pair-ssh.sh b --wait"
