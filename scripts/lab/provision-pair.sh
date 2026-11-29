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

# virtio-fs: one host tmpfs directory exported into BOTH guests (so a file
# written in guest A is read in guest B through the host page cache), via one
# unprivileged virtiofsd per guest. Set PAIR_VIRTIOFS=0 to skip the virtio-fs
# lane (ivshmem + vsock still come up).
PAIR_VIRTIOFS="${PAIR_VIRTIOFS:-1}"
VFS_DIR="${VFS_DIR:-/dev/shm/${LAB_PREFIX}-vfs}"
VFS_TAG="${VFS_TAG:-lowlatfs}"
VIRTIOFSD="${VIRTIOFSD:-/usr/libexec/virtiofsd}"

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

# ---- Shared virtio-fs directory + per-guest virtiofsd -----------------------
if [[ "$PAIR_VIRTIOFS" == "1" ]]; then
  [[ -x "$VIRTIOFSD" ]] || die "virtiofsd not found at $VIRTIOFSD (dnf install virtiofsd); set PAIR_VIRTIOFS=0 to skip the virtio-fs lane"
  step "creating shared virtio-fs dir $VFS_DIR + per-guest virtiofsd"
  mkdir -p "$VFS_DIR"
fi

# Start an unprivileged virtiofsd exporting $VFS_DIR on a per-guest socket.
# --sandbox none avoids the user-namespace/CAP_SYS_ADMIN path (this host is
# unprivileged); passthrough still serves the shared dir. Runs in the
# background; its pid is tracked so pair-down.sh can stop it.
start_virtiofsd() {  # name -> echoes socket path
  local name="$1"
  local sock="$CACHE_DIR/${name}-virtiofs.sock"
  local log="$CACHE_DIR/${name}-virtiofsd.log"
  local pidf="$CACHE_DIR/${name}-virtiofsd.pid"
  rm -f "$sock"
  # --cache never: no metadata/data caching in the guest, so a file written in
  # one guest is visible in the other on the next access instead of after the
  # (default ~1s) attribute-cache timeout. That timeout, not the transport,
  # otherwise dominates a cross-guest file ping-pong and makes the number
  # measure the cache rather than virtio-fs. --sandbox none keeps virtiofsd
  # unprivileged on this host (no user namespace / CAP_SYS_ADMIN).
  "$VIRTIOFSD" --socket-path="$sock" --shared-dir="$VFS_DIR" \
    --sandbox none --cache never \
    >"$log" 2>&1 &
  echo $! > "$pidf"
  local _i
  for _i in $(seq 1 50); do [[ -S "$sock" ]] && break; sleep 0.1; done
  [[ -S "$sock" ]] || die "virtiofsd for $name did not create $sock (see $log)"
  echo "$sock"
}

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

  # Memory + virtio-fs. vhost-user-fs needs the guest RAM to be a shared memory
  # object (so virtiofsd can reach guest buffers), so when the virtio-fs lane is
  # on the guest RAM is a shared memfd; otherwise it is ordinary anonymous RAM.
  local machine="q35,accel=kvm"
  local -a mem_args=(-m "$RAM_MB")
  local -a vfs_args=()
  if [[ "$PAIR_VIRTIOFS" == "1" ]]; then
    local vfs_sock; vfs_sock="$(start_virtiofsd "$name")"
    machine="q35,accel=kvm,memory-backend=mem"
    mem_args=(-m "$RAM_MB" -object "memory-backend-memfd,id=mem,size=${RAM_MB}M,share=on")
    vfs_args=(-chardev "socket,id=charfs,path=${vfs_sock}"
              -device "vhost-user-fs-pci,chardev=charfs,tag=${VFS_TAG}")
  fi

  : > "$console"
  qemu-system-x86_64 \
    -name "$name" \
    -machine "$machine" \
    -cpu host \
    -smp "$VCPUS" \
    "${mem_args[@]}" \
    -drive file="$overlay",if=virtio,format=qcow2 \
    -drive file="$seed",media=cdrom \
    -nic "$netdev" \
    -object "$ivshmem_obj" \
    -device ivshmem-plain,memdev=ivshmem \
    -device vhost-vsock-pci,guest-cid="$cid" \
    "${vfs_args[@]}" \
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
