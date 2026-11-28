#!/usr/bin/env bash
#
# provision-vm.sh — boot a throwaway Fedora KVM guest for the Chapter 10
# ("taming the host") lab by running qemu-system-x86_64 DIRECTLY as this user,
# without libvirt.
#
#   export LAB_PREFIX=lowlat
#   ./provision-vm.sh "$LAB_PREFIX-target"
#
# Why direct qemu and not libvirt: on this host the libvirt path was unreachable
# in every transport we tried. vsock-ssh never started in the guest; the passt
# backend handed the guest no IPv4 (so cloud-init's dnf hung); and the
# qemu-guest-agent is SELinux-confined (virt_qemu_ga_t), so the guest could not
# even be inspected to debug it. Running qemu as the user sidesteps all of that:
#
#   - SLIRP user networking gives the guest a working IPv4 (10.0.2.15) with
#     outbound NAT and DNS from qemu's built-in services, so dnf reaches the
#     Fedora mirrors. No bridge, no NAT chain, no host firewall rule, so Docker's
#     FORWARD DROP cannot interfere.
#   - A hostfwd maps host loopback to the guest sshd:
#         host 127.0.0.1:${SSH_FWD_PORT} -> guest:22   (./lab-ssh.sh <vm>)
#   - A serial console log file, owned by this user, captures the full boot and
#     cloud-init output for debugging (no svirt labeling in the way).
#
# Still a throwaway KVM VM; still entirely unprivileged. No sudo, no kernel, boot
# parameter, sysctl, package or network change on the host (see CLAUDE.md,
# "Never change the development host"). /dev/kvm is world-accessible here (0666).
#
# The base image is pinned to Fedora 44 (the lgtm-systems-programming lab's
# validated version); the shipped C++ binary is built fully static (see
# examples/10-taming-the-host/demo.sh) so the guest's glibc version does not
# matter. With SLIRP the Fedora version does not affect networking anyway.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"

# ---- Config -----------------------------------------------------------------
LAB_PREFIX="${LAB_PREFIX:-lowlat}"
VM_NAME="${1:?usage: provision-vm.sh <vm-name>  (e.g. $LAB_PREFIX-target)}"
VCPUS="${VCPUS:-2}"
RAM_MB="${RAM_MB:-4096}"
DISK_GB="${DISK_GB:-20}"
SSH_FWD_PORT="${SSH_FWD_PORT:-2222}"

FEDORA_VER="${FEDORA_VER:-44}"
BASE_URL="https://download.fedoraproject.org/pub/fedora/linux/releases/${FEDORA_VER}/Cloud/x86_64/images"
# Confirmed present at BASE_URL via `curl -sI` on 2026-11-28 (HTTP 200).
BASE_IMG="${BASE_IMG:-Fedora-Cloud-Base-Generic-${FEDORA_VER}-1.7.x86_64.qcow2}"
CACHE_DIR="${LAB_CACHE:-$HOME/${LAB_PREFIX}-lab}"

# Dedicated, passphrase-less lab keypair under the cache dir. The lab authorizes
# and uses this key, never the developer's personal key: the host's gcr-ssh-agent
# holds the passphrase-protected personal key and hangs on signing for this path,
# and a lab key keeps the throwaway guest's trust separate from the real identity.
# Auto-generated in pre-flight if absent.
LAB_KEY="${LAB_KEY:-$CACHE_DIR/lab_key}"
SSH_PUBKEY="${SSH_PUBKEY:-$LAB_KEY.pub}"

OVERLAY="$CACHE_DIR/${VM_NAME}.qcow2"
SEED="$CACHE_DIR/${VM_NAME}-seed.img"
CONSOLE_LOG="$CACHE_DIR/${VM_NAME}-console.log"
QMP_SOCK="$CACHE_DIR/${VM_NAME}-qmp.sock"
PIDFILE="$CACHE_DIR/${VM_NAME}.pid"

RED=$'\033[0;31m'; GRN=$'\033[0;32m'; CYN=$'\033[0;36m'; YLW=$'\033[1;33m'; RST=$'\033[0m'
step() { echo "${CYN}━━ $*${RST}"; }
ok()   { echo "${GRN}✓ $*${RST}"; }
warn() { echo "${YLW}⚠ $*${RST}"; }
die()  { echo "${RED}✗ $*${RST}" >&2; exit 1; }

# ---- Pre-flight -------------------------------------------------------------
command -v qemu-system-x86_64 >/dev/null || die "qemu-system-x86_64 not found (dnf install qemu-system-x86)"
command -v qemu-img >/dev/null || die "qemu-img not found (dnf install qemu-img)"
command -v cloud-localds >/dev/null || die "cloud-localds not found (dnf install cloud-utils)"
[[ -r /dev/kvm && -w /dev/kvm ]] || die "/dev/kvm not accessible — cannot use KVM acceleration"

if [[ -f "$PIDFILE" ]] && kill -0 "$(cat "$PIDFILE" 2>/dev/null)" 2>/dev/null; then
  die "a qemu for '$VM_NAME' is already running (pid $(cat "$PIDFILE")) — run ./destroy-vm.sh $VM_NAME first"
fi

mkdir -p "$CACHE_DIR"

# Ensure the dedicated lab keypair exists (passphrase-less, lab-only).
if [[ "$SSH_PUBKEY" == "$LAB_KEY.pub" && ! -f "$LAB_KEY" ]]; then
  step "generating dedicated lab ssh key: $LAB_KEY"
  ssh-keygen -t ed25519 -N '' -C "${LAB_PREFIX}-lab" -f "$LAB_KEY" >/dev/null
fi
[[ -f "$SSH_PUBKEY" ]] || die "no SSH public key at $SSH_PUBKEY"

# RELAUNCH=1 boots an existing overlay + seed again (used by lab-up.sh) instead
# of recreating them, so a stopped guest restarts with its state intact.
if [[ "${RELAUNCH:-0}" == "1" ]]; then
  [[ -f "$OVERLAY" && -f "$SEED" ]] || die "RELAUNCH=1 but no existing overlay/seed for $VM_NAME — provision it first"
  ok "relaunching existing overlay: $OVERLAY"
else
  # ---- Base image -----------------------------------------------------------
  step "ensuring Fedora ${FEDORA_VER} Cloud Base image is cached"
  if [[ ! -f "$CACHE_DIR/$BASE_IMG" ]]; then
    warn "downloading $BASE_IMG (verify the exact filename at $BASE_URL)"
    curl -fL --retry 3 -o "$CACHE_DIR/$BASE_IMG" "$BASE_URL/$BASE_IMG"
  fi
  ok "base image present: $CACHE_DIR/$BASE_IMG"

  # ---- Per-VM overlay disk --------------------------------------------------
  step "creating ${DISK_GB}G overlay disk for $VM_NAME"
  # Idempotent: clear a prior (even failed) run's overlay/seed before recreating.
  rm -f "$OVERLAY" "$SEED"
  qemu-img create -f qcow2 -F qcow2 -b "$CACHE_DIR/$BASE_IMG" "$OVERLAY" "${DISK_GB}G"
  ok "overlay: $OVERLAY"

  # ---- cloud-init seed ------------------------------------------------------
  step "building cloud-init seed for $VM_NAME"
  PUBKEY_CONTENT="$(cat "$SSH_PUBKEY")"
  TMP_USERDATA="$(mktemp)"
  sed -e "s|__HOSTNAME__|${VM_NAME}|g" \
      -e "s|__SSH_PUBKEY__|${PUBKEY_CONTENT}|g" \
      cloud-init/user-data.tmpl > "$TMP_USERDATA"
  cloud-localds "$SEED" "$TMP_USERDATA" cloud-init/meta-data
  rm -f "$TMP_USERDATA"
  ok "seed: $SEED"
fi

# ---- Boot the guest (direct qemu, daemonized) -------------------------------
step "booting $VM_NAME ($VCPUS vCPU / ${RAM_MB}MB / ${DISK_GB}G), SLIRP user-net, ssh on 127.0.0.1:${SSH_FWD_PORT}"
: > "$CONSOLE_LOG"
rm -f "$QMP_SOCK" "$PIDFILE"
qemu-system-x86_64 \
  -name "$VM_NAME" \
  -machine q35,accel=kvm \
  -cpu host \
  -smp "$VCPUS" \
  -m "$RAM_MB" \
  -drive file="$OVERLAY",if=virtio,format=qcow2 \
  -drive file="$SEED",media=cdrom \
  -nic user,model=virtio-net-pci,hostfwd=tcp:127.0.0.1:"${SSH_FWD_PORT}"-:22 \
  -display none \
  -serial file:"$CONSOLE_LOG" \
  -qmp unix:"$QMP_SOCK",server=on,wait=off \
  -pidfile "$PIDFILE" \
  -daemonize

# A fresh guest presents a new host key on the forwarded port; drop any stale one.
ssh-keygen -q -f "$CACHE_DIR/known_hosts" -R "[127.0.0.1]:${SSH_FWD_PORT}" >/dev/null 2>&1 || true
ok "guest $VM_NAME booting (pid $(cat "$PIDFILE" 2>/dev/null))"
echo
echo "Watch it come up (full boot + cloud-init output):"
echo "    tail -f $CONSOLE_LOG"
echo "Wait for ssh, then confirm readiness (expect 'lab-ready: READY'):"
echo "    ./lab-ssh.sh $VM_NAME --wait && ./lab-ssh.sh $VM_NAME cat /var/log/lab-ready"
