#!/usr/bin/env bash
#
# demo.sh - Appendix A, inter-VM IPC. Measures a parcel-handoff round trip over
# three transports between two throwaway KVM guests, and writes the distributions
# into results/. Runs qemu directly as this user (no libvirt, no host change, no
# sudo on the host; the in-guest benchmark uses the guest's own root).
#
#   ./demo.sh build       # host: build the static libc++ ipc_bench for the guests
#   ./demo.sh provision    # boot the two-guest pair (shared ivshmem + vsock + virtio-fs)
#   ./demo.sh run          # ship the binary, run all three lanes, collect results/
#   ./demo.sh down         # stop the pair and clean up
#   ./demo.sh all          # build only (provision/run/down are serial + interactive)
#
# Why the in-guest runs use sudo: the ivshmem lane mmaps the device BAR via
# /sys/bus/pci/.../resource2, which is root-only in the guest. Every lane runs
# under the guest's sudo so the spdlog log file has one consistent owner (a
# root-created logs/ dir would otherwise break a later non-root lane).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
LAB="$REPO_ROOT/scripts/lab"
RESULTS="$SCRIPT_DIR/results"

# The guests boot Fedora 44 (older glibc than this host); the binary is built
# with a static libc++ stack (libc/libm stay dynamic, as in Chapter 10) so it
# runs there. See examples/10-taming-the-host/demo.sh for the same recipe.
STATIC_BUILD="$REPO_ROOT/build-release-static"
BINARY="$STATIC_BUILD/examples/12-inter-vm-ipc/cpp/ipc_bench"

# Iteration counts: the fast lanes take many samples; virtio-fs is milliseconds
# per round trip (a filesystem is the wrong tool for a hot-path handoff), so it
# takes a smaller, still-representative sample.
BIG_ENV="IPC_ITERATIONS=${IPC_ITERATIONS:-20000} IPC_WARMUP=${IPC_WARMUP:-1000}"
FS_ENV="IPC_ITERATIONS=${IPC_FS_ITERATIONS:-2000} IPC_WARMUP=${IPC_FS_WARMUP:-200}"
VSOCK_PORT="${VSOCK_PORT:-9999}"

ssh_a() { "$LAB/pair-ssh.sh" a "$@"; }
ssh_b() { "$LAB/pair-ssh.sh" b "$@"; }
ship() {  # scp a file to both guests' home
  local f="$1"
  local cache="${LAB_CACHE:-$HOME/${LAB_PREFIX:-lowlat}-lab}"
  local key="$cache/lab_key"
  local opts=(-i "$key" -o IdentitiesOnly=yes -o IdentityAgent=none
              -o StrictHostKeyChecking=no -o UserKnownHostsFile="$cache/known_hosts")
  scp "${opts[@]}" -P "${PORT_A:-2222}" "$f" "fedora@127.0.0.1:/home/fedora/$(basename "$f")" >/dev/null
  scp "${opts[@]}" -P "${PORT_B:-2223}" "$f" "fedora@127.0.0.1:/home/fedora/$(basename "$f")" >/dev/null
}

build() {
  if [ ! -x "$REPO_ROOT/.toolchain/llvm-23.1.6/bin/clang++" ]; then
    echo "demo.sh: toolchain missing; run scripts/bootstrap-toolchain.sh first" >&2
    exit 1
  fi
  # shellcheck disable=SC1090
  eval "$("$REPO_ROOT/scripts/toolchain-env.sh")"
  ( cd "$REPO_ROOT"
    conan install . -pr:a conan/profiles/clang23 \
      -s compiler.libcxx=libc++ -s build_type=Release \
      --build=missing -of build-release-static
    cmake -S . -B build-release-static \
      -DCMAKE_TOOLCHAIN_FILE=build-release-static/conan_toolchain.cmake \
      -DCMAKE_BUILD_TYPE=Release -DENABLE_CLANG_TIDY=OFF \
      -DCMAKE_CXX_FLAGS=-stdlib=libc++ -DCMAKE_EXE_LINKER_FLAGS=-stdlib=libc++ \
      -DCH12_STATIC_RELEASE=ON
    cmake --build build-release-static --target ipc_bench )
  echo "built: $BINARY"
  command -v ldd >/dev/null 2>&1 && { echo "--- ldd (expect only libc/libm + loader) ---"; ldd "$BINARY" || true; }
}

require_binary() {
  [ -x "$BINARY" ] || { echo "demo.sh: $BINARY missing; run ./demo.sh build first" >&2; exit 1; }
}

provision() { "$LAB/provision-pair.sh"; ssh_a --wait; ssh_b --wait; }

run() {
  require_binary
  mkdir -p "$RESULTS"
  echo "shipping binary + profile.sh to both guests"
  ship "$BINARY"; ship "$REPO_ROOT/scripts/profile.sh"
  ssh_a "chmod +x ipc_bench profile.sh"; ssh_b "chmod +x ipc_bench profile.sh"
  ssh_a "sudo mkdir -p /mnt/vfs && sudo mountpoint -q /mnt/vfs || sudo mount -t virtiofs lowlatfs /mnt/vfs; sudo chmod 777 /mnt/vfs"
  ssh_b "sudo mkdir -p /mnt/vfs && sudo mountpoint -q /mnt/vfs || sudo mount -t virtiofs lowlatfs /mnt/vfs; sudo chmod 777 /mnt/vfs"
  for g in a b; do "$LAB/pair-ssh.sh" "$g" "sudo rm -rf /home/fedora/logs" 2>/dev/null || true; done

  echo "== ivshmem lane =="
  ssh_b "sudo env $BIG_ENV /home/fedora/ipc_bench ivshmem-echo </dev/null >/tmp/e.log 2>&1" & local eb=$!
  sleep 3
  ssh_a "./profile.sh ipc-ivshmem ivshmem | sudo env $BIG_ENV /home/fedora/ipc_bench ivshmem-client" > "$RESULTS/ivshmem.txt"
  wait "$eb" 2>/dev/null || true

  echo "== vsock lane (host echo) =="
  env $BIG_ENV "$BINARY" vsock-echo --port "$VSOCK_PORT" </dev/null >/tmp/ve.log 2>&1 & local ve=$!
  sleep 1
  ssh_a "./profile.sh ipc-vsock vsock | sudo env $BIG_ENV /home/fedora/ipc_bench vsock-client --cid 2 --port $VSOCK_PORT" > "$RESULTS/vsock.txt"
  kill "$ve" 2>/dev/null || true; wait "$ve" 2>/dev/null || true

  echo "== virtio-fs lane =="
  ssh_a "sudo rm -f /mnt/vfs/*.bin" 2>/dev/null || true
  ssh_b "sudo env $FS_ENV /home/fedora/ipc_bench virtiofs-echo --dir /mnt/vfs </dev/null >/tmp/f.log 2>&1" & local fb=$!
  sleep 2
  ssh_a "./profile.sh ipc-virtiofs virtiofs | sudo env $FS_ENV /home/fedora/ipc_bench virtiofs-client --dir /mnt/vfs" > "$RESULTS/virtiofs.txt"
  wait "$fb" 2>/dev/null || true

  echo "results written to results/{ivshmem,vsock,virtiofs}.txt"
  grep -hE "transport=|_rtt_p50_us|_rtt_p99_us|_rtt_p999_us" "$RESULTS"/{ivshmem,vsock,virtiofs}.txt
}

down() { "$LAB/pair-down.sh"; }

case "${1:-all}" in
  build)     build ;;
  provision) provision ;;
  run)       run ;;
  down)      down ;;
  all)       build ;;
  *) echo "usage: $0 {build|provision|run|down|all}" >&2; exit 2 ;;
esac
