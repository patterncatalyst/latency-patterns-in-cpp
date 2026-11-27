#!/usr/bin/env bash
#
# examples/10-taming-the-host/demo.sh
#
#   ./demo.sh build         # host: build the static libc++ release binary
#   ./demo.sh provision     # lab: create the lowlat-target guest, wait, check readiness
#   ./demo.sh snapshot [n]  # lab: snapshot the guest (default name: lab-ready)
#   ./demo.sh before        # guest: ship binary in, run untuned lane + cyclictest (stock boot)
#   ./demo.sh tune          # lab: install RT (if available), isolate a vCPU, reboot, verify
#   ./demo.sh after         # guest: run tamed lanes + cyclictest on the isolated vCPU
#   ./demo.sh down          # lab: graceful shutdown of the guest
#   ./demo.sh all           # just the host build (the guest steps are serial + interactive)
#
# Unlike the other chapters' demos, Chapter 10 runs its measured binary INSIDE a
# throwaway KVM guest (lowlat-target), never on this machine: isolcpus, SCHED_FIFO,
# mlock, and cyclictest are privileged/real-time work, and this repo never touches
# the development host's kernel, boot params, or scheduler, and never runs sudo on
# the host (see CLAUDE.md, "Never change the development host"). Every privileged
# command here runs as the guest's own user, inside the VM, over the lab's vsock
# ssh. The host only builds a binary and copies files in and out.
#
# The guest boots with --cpu host-passthrough, so its /proc/cpuinfo exposes the
# real host CPU model. profile.sh never prints a CPU model, and every file pulled
# back is run through scrub-host-ids.py and then validate.py before it is trusted
# (see CLAUDE.md, "Public-repo host-id scrub rule").
#
# The guest steps are strictly serial: there is one guest and a wedged guest takes
# the run with it. Run them one at a time, in order: provision -> snapshot ->
# before -> tune -> after. Snapshots make a re-run cheap.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
RESULTS_DIR="$SCRIPT_DIR/results"
LAB="$REPO_ROOT/scripts/lab"

export LAB_PREFIX="${LAB_PREFIX:-lowlat}"
export LIBVIRT_DEFAULT_URI="${LIBVIRT_DEFAULT_URI:-qemu:///system}"
VM="${TARGET_VM:-${LAB_PREFIX}-target}"

# Host build tree for the statically linked libc++ release binary. The binary is
# fully static for libc++/libc++abi/libunwind/libgcc_s (ldd shows only libc/libm
# + loader), so it runs on the Fedora guest with no toolchain present. This tree
# is configured entirely with -stdlib=libc++; do not reuse the repo's shared
# build-release tree (default libstdc++) for it, that would be an ABI mix.
STATIC_BUILD="$REPO_ROOT/build-release-static"
BINARY="$STATIC_BUILD/examples/10-taming-the-host/cpp/ch10_taming_the_host"

# cyclictest run shape (loops kept modest so a guest run is minutes, not hours).
CT_LOOPS="${CT_LOOPS:-100000}"
CT_INTERVAL="${CT_INTERVAL:-200}"
CT_HISTMAX="${CT_HISTMAX:-2000}"
CT_PRIORITY="${CT_PRIORITY:-80}"

# Remote working dir inside the guest.
GUEST_DIR="ch10"

SUBCOMMAND="${1:-all}"

ssh_vm()  { "$LAB/lab-ssh.sh" "$VM" "$@"; }
scp_cfg() { "$LAB/lab-ssh.sh" --config; }

# --- host build ------------------------------------------------------------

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
      -DCH10_STATIC_RELEASE=ON
    cmake --build build-release-static --target ch10_taming_the_host )
  echo "built: $BINARY"
  if command -v ldd >/dev/null 2>&1; then
    echo "--- ldd (expect only libc/libm + loader) ---"; ldd "$BINARY" || true
  fi
}

require_binary() {
  [ -x "$BINARY" ] || { echo "demo.sh: $BINARY missing; run ./demo.sh build first" >&2; exit 1; }
}

# --- lab lifecycle ---------------------------------------------------------

provision() {
  "$LAB/provision-vm.sh" "$VM"
  "$LAB/lab-ssh.sh" "$VM" --wait
  echo "--- /var/log/lab-ready ---"
  ssh_vm cat /var/log/lab-ready || true
}

snapshot() { "$LAB/snapshot-vm.sh" "$VM" "${2:-lab-ready}"; }
down()     { "$LAB/lab-down.sh"; }

tune() { "$LAB/tune-vm.sh" "$VM"; }

# --- measurement runs in the guest -----------------------------------------

# Copy the binary and the two host-id tools into the guest.
ship() {
  require_binary
  ssh_vm mkdir -p "$GUEST_DIR/results"
  scp -F "$(scp_cfg)" -q \
    "$BINARY" \
    "$REPO_ROOT/scripts/profile.sh" \
    "$REPO_ROOT/scripts/scrub-host-ids.py" \
    "$VM:$GUEST_DIR/"
}

# Pull one results file back, scrub it host-side (belt and suspenders over the
# binary's own scrub), and fail if validate.py finds a host-id leak.
pull_scrub() {
  local remote="$1" local_name="$2"
  mkdir -p "$RESULTS_DIR"
  scp -F "$(scp_cfg)" -q "$VM:$remote" "$RESULTS_DIR/$local_name"
  python3 -I "$REPO_ROOT/scripts/scrub-host-ids.py" --filter \
    < "$RESULTS_DIR/$local_name" > "$RESULTS_DIR/$local_name.scrubbed"
  mv "$RESULTS_DIR/$local_name.scrubbed" "$RESULTS_DIR/$local_name"
}

# Run cyclictest in the guest and turn its histogram into percentiles host-side.
# $1 = label (before|after), remaining args = extra cyclictest flags (affinity/policy).
run_cyclictest() {
  local label="$1"; shift
  echo "--- cyclictest ($label), $CT_LOOPS loops @ ${CT_INTERVAL}us ---"
  # cyclictest needs RT priority + mlock: guest sudo, inside the VM only.
  ssh_vm sudo cyclictest --mlockall --priority="$CT_PRIORITY" \
      --interval="$CT_INTERVAL" --loops="$CT_LOOPS" \
      --histogram="$CT_HISTMAX" --quiet "$@" \
    > "/tmp/ch10-cyclictest-$label.raw"
  python3 -I "$REPO_ROOT/scripts/scrub-host-ids.py" --filter \
    < "/tmp/ch10-cyclictest-$label.raw" > "$RESULTS_DIR/cyclictest-$label.txt"
  rm -f "/tmp/ch10-cyclictest-$label.raw"
  echo "--- cyclictest ($label) percentiles ---"
  python3 -I "$REPO_ROOT/scripts/cyclictest-percentiles.py" \
      --prefix "cyclictest_$label" < "$RESULTS_DIR/cyclictest-$label.txt"
}

# BEFORE: stock kernel, no isolation. Untuned harness lane + an un-pinned cyclictest.
before() {
  mkdir -p "$RESULTS_DIR"
  ship
  echo "--- harness: untuned lane (stock boot) ---"
  ssh_vm "cd $GUEST_DIR && ./profile.sh ch10-before none | ./ch10_taming_the_host untuned results scrub-host-ids.py python3"
  pull_scrub "$GUEST_DIR/results/taming-the-host.txt" "taming-the-host-before.txt"
  run_cyclictest before
  echo "before: results in $RESULTS_DIR (taming-the-host-before.txt, cyclictest-before.txt)"
}

# AFTER: RT/isolated boot. All tamed lanes + cyclictest pinned to the isolated vCPU
# under SCHED_FIFO. ISOLATED_CORE is whatever tune-vm.sh isolated (default last vCPU).
after() {
  mkdir -p "$RESULTS_DIR"
  local core
  core="${ISOLATED_CORE:-$(ssh_vm 'nproc' | awk '{print $1-1}')}"
  ship
  echo "--- harness: all lanes (RT/isolated boot), pinned to vCPU $core ---"
  ssh_vm "cd $GUEST_DIR && ./profile.sh ch10-after cpu$core | sudo ./ch10_taming_the_host all results scrub-host-ids.py python3"
  pull_scrub "$GUEST_DIR/results/taming-the-host.txt" "taming-the-host-after.txt"
  run_cyclictest after --affinity="$core" --policy=fifo
  echo "after: results in $RESULTS_DIR (taming-the-host-after.txt, cyclictest-after.txt)"
}

case "$SUBCOMMAND" in
  build)     build ;;
  provision) provision ;;
  snapshot)  snapshot "$@" ;;
  before)    before ;;
  tune)      tune ;;
  after)     after ;;
  down)      down ;;
  all)       build ;;
  *)
    echo "usage: $0 {build|provision|snapshot|before|tune|after|down|all}" >&2
    exit 2 ;;
esac
