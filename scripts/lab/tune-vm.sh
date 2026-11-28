#!/usr/bin/env bash
# tune-vm.sh — tune a lowlat lab guest for Chapter 10 ("taming the host").
#
# Installs realtime-tests (cyclictest), applies CPU-isolation kernel cmdline
# params (isolcpus/nohz_full/rcu_nocbs) plus preempt=full for one chosen vCPU,
# sets that boot entry as default BY BLS ENTRY ID, reboots, and verifies the
# boot took.
#
# The measured spine is Fedora's STOCK kernel with isolation + full preemption:
# isolcpus/nohz_full/rcu_nocbs clear and quiet the isolated vCPU, preempt=full
# makes the CONFIG_PREEMPT_DYNAMIC stock kernel fully preemptible, and the C++
# example applies SCHED_FIFO and mlock itself. A full PREEMPT_RT kernel is
# attempted opportunistically from a COPR (Fedora ships none in base/updates)
# and used as a bonus boot target IF it installs; its absence is not fatal, and
# the chapter names PREEMPT_RT as the further step beyond what is measured here.
#
# Runs entirely over the lab's vsock ssh (lab-ssh.sh), INTO THE GUEST. Every
# privileged command below is `sudo` as the guest's own `fedora` user, inside
# the throwaway VM. This script contains no host sudo and makes no host
# mutation — see CLAUDE.md, "Never change the development host".
#
#   ./tune-vm.sh lowlat-target                 # install, tune, reboot, verify
#   ./tune-vm.sh --verify-only lowlat-target   # re-run just the verify checks
#
# Env overrides:
#   ISOLATED_CORE       vCPU index to isolate (default: last vCPU, nproc - 1)
#   RT_KERNEL_COPR      COPR to try for kernel-rt (default: @kernel-vanilla/stable).
#                       Fedora ships no kernel-rt in base/updates (confirmed via
#                       dnf search/provides, 2026-11-27); this COPR is sometimes
#                       genuinely empty for a release, so the install is best
#                       effort and never fatal.
#   RT_KERNEL_PACKAGES  space-separated kernel-rt package names to try
#   SKIP_RT_KERNEL=1    do not even attempt the kernel-rt COPR; stock kernel only
#   RT_BLS_ID           skip BLS-entry auto-detection, use this id verbatim
#   WAIT_TRIES          ssh-over-vsock reboot-wait retries (default: 60)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

RT_KERNEL_COPR="${RT_KERNEL_COPR:-@kernel-vanilla/stable}"
RT_KERNEL_PACKAGES="${RT_KERNEL_PACKAGES:-kernel-rt kernel-rt-core kernel-rt-modules kernel-rt-modules-extra}"
SKIP_RT_KERNEL="${SKIP_RT_KERNEL:-0}"

RED=$'\033[0;31m'; GRN=$'\033[0;32m'; CYN=$'\033[0;36m'; YLW=$'\033[1;33m'; RST=$'\033[0m'
step() { echo "${CYN}━━ $*${RST}"; }
ok()   { echo "${GRN}✓ $*${RST}"; }
warn() { echo "${YLW}⚠ $*${RST}"; }
die()  { echo "${RED}✗ $*${RST}" >&2; exit 1; }

usage() { echo "usage: $(basename "$0") [--verify-only] <vm-name>" >&2; }

ssh_vm() { "$SCRIPT_DIR/lab-ssh.sh" "$VM" "$@"; }

VERIFY_ONLY=0
if [[ "${1:-}" == "--verify-only" ]]; then
  VERIFY_ONLY=1
  shift
fi
VM="${1:-}"
if [[ -z "$VM" ]]; then
  usage
  exit 1
fi

# run_verify ALWAYS requires the isolation cmdline and preempt=full to be live.
# It requires PREEMPT_RT only when $1 == "rt" (an RT kernel was installed and
# selected); on the stock-kernel spine it reports the preemption model instead
# of failing on a missing PREEMPT_RT token.
run_verify() {
  local expect_rt="${1:-stock}"
  step "verifying isolation + preemption on ${VM} (expecting: ${expect_rt} kernel)"
  if ssh_vm bash -s -- "${ISOLATED_CORE}" "${expect_rt}" <<'REMOTE'
set -euo pipefail
isolated_core="$1"
expect_rt="$2"
fail=0

krel="$(uname -r)"
kver="$(uname -v)"
echo "kernel: ${krel} (${kver})"

if printf '%s' "$kver" | grep -qi 'PREEMPT_RT'; then
  echo "preemption: PREEMPT_RT kernel"
  rt_running=1
else
  echo "preemption: stock kernel (not PREEMPT_RT)"
  rt_running=0
fi

if [ "$expect_rt" = "rt" ] && [ "$rt_running" -ne 1 ]; then
  echo "expected a PREEMPT_RT kernel but booted a stock one" >&2
  fail=1
fi

cmdline=" $(cat /proc/cmdline) "
for tok in "isolcpus=${isolated_core}" "nohz_full=${isolated_core}" "rcu_nocbs=${isolated_core}" "preempt=full"; do
  case "$cmdline" in
    *" ${tok} "*) echo "cmdline token present: ${tok}" ;;
    *)
      echo "cmdline token MISSING: ${tok}" >&2
      fail=1
      ;;
  esac
done

if [ "$fail" -ne 0 ]; then
  echo "VERIFY: FAILED -- the isolation/preemption boot did not take" >&2
  exit 1
fi
echo "VERIFY: PASSED"
REMOTE
  then
    ok "verify passed on ${VM} (isolated core ${ISOLATED_CORE})"
  else
    die "verify FAILED on ${VM} -- see output above. The guest is likely still on its stock cmdline; do not trust any cyclictest run until this passes."
  fi
}

step "confirming ${VM} is reachable over lab ssh"
ssh_vm true || die "cannot reach ${VM} over lab ssh -- is it running? try scripts/lab/lab-up.sh first"

if [[ -z "${ISOLATED_CORE:-}" ]]; then
  nproc_out="$(ssh_vm nproc)"
  [[ "$nproc_out" =~ ^[0-9]+$ ]] || die "could not determine vCPU count on ${VM} (nproc returned '${nproc_out}')"
  ISOLATED_CORE=$((nproc_out - 1))
fi
[[ "$ISOLATED_CORE" -ge 0 ]] || die "ISOLATED_CORE computed as ${ISOLATED_CORE}; need at least 1 vCPU on ${VM}"
ok "isolating vCPU ${ISOLATED_CORE} on ${VM}"

if [[ "$VERIFY_ONLY" -eq 1 ]]; then
  # Re-derive which kernel is expected from what is actually installed.
  if ssh_vm rpm -q kernel-rt-core >/dev/null 2>&1; then run_verify rt; else run_verify stock; fi
  exit 0
fi

step "ensuring realtime-tests (cyclictest) is installed on ${VM}"
ssh_vm sudo bash -s <<'REMOTE'
set -euo pipefail
if ! rpm -q realtime-tests >/dev/null 2>&1; then
  dnf -y install realtime-tests
fi
command -v cyclictest >/dev/null 2>&1 \
  || { echo "cyclictest still missing after installing realtime-tests" >&2; exit 1; }
echo "confirmed: cyclictest present"
REMOTE
ok "cyclictest present on ${VM}"

# Opportunistic RT kernel: try the COPR, never fatal. RT_AVAILABLE drives entry
# selection and verify expectation below.
RT_AVAILABLE=0
if [[ "$SKIP_RT_KERNEL" != "1" ]]; then
  step "attempting opportunistic PREEMPT_RT kernel from ${RT_KERNEL_COPR} (non-fatal)"
  if ssh_vm sudo bash -s -- "${RT_KERNEL_COPR}" "${RT_KERNEL_PACKAGES}" <<'REMOTE'
set -euo pipefail
copr="$1"
pkgs="$2"
if rpm -q kernel-rt-core >/dev/null 2>&1; then
  echo "kernel-rt-core already present"
  exit 0
fi
echo "enabling ${copr} and trying: ${pkgs}"
if ! dnf -y copr enable "$copr"; then
  echo "could not enable COPR ${copr}" >&2; exit 1
fi
# shellcheck disable=SC2086  # deliberate space-separated package list
if ! dnf -y --setopt=allow_vendor_change=1 install $pkgs; then
  echo "kernel-rt packages not installable from ${copr} (COPR chroot may be empty)" >&2; exit 1
fi
rpm -q kernel-rt-core >/dev/null 2>&1
REMOTE
  then
    RT_AVAILABLE=1
    ok "PREEMPT_RT kernel installed on ${VM} (bonus lane available)"
  else
    warn "no PREEMPT_RT kernel available; measuring on the stock kernel spine (isolation + preempt=full + SCHED_FIFO + mlock). This is the documented fallback."
  fi
else
  warn "SKIP_RT_KERNEL=1; stock kernel spine only"
fi

step "selecting boot entry, appending isolation cmdline + preempt=full, setting default (by BLS id)"
# Pass RT_BLS_ID as a "-" sentinel when empty: ssh joins the command args with
# spaces, so an empty positional arg is silently dropped and shifts $3 off the
# end (bash -s with set -u then aborts on $3). "-" means "auto-detect".
ssh_vm sudo bash -s -- "${ISOLATED_CORE}" "${RT_BLS_ID:--}" "${RT_AVAILABLE}" <<'REMOTE'
set -euo pipefail
isolated_core="$1"
bls_id="$2"
rt_available="$3"
[ "$bls_id" = "-" ] && bls_id=""

krel="$(uname -r)"

pick_entry() {
  # When an RT kernel is installed, target its BLS entry; otherwise target the
  # entry for the currently-running stock kernel. Rescue entries are excluded.
  local want_rt="$1" f
  for f in /boot/loader/entries/*.conf; do
    [ -f "$f" ] || continue
    case "$f" in *rescue*) continue ;; esac
    if [ "$want_rt" = "1" ]; then
      grep -qiE '(^|[^a-z0-9])rt([.+_-]|[^a-z0-9]|$)' "$f" && printf '%s\n' "$f"
    else
      # stock: match the running kernel release, and do NOT match an rt entry
      if grep -q "vmlinuz-${krel}\b" "$f" 2>/dev/null || [ "$f" = "/boot/loader/entries/$(cat /etc/machine-id)-${krel}.conf" ]; then
        case "$f" in *rt*) continue ;; esac
        printf '%s\n' "$f"
      fi
    fi
  done
}

if [ -z "$bls_id" ]; then
  mapfile -t candidates < <(pick_entry "$rt_available")
  if [ "${#candidates[@]}" -ne 1 ]; then
    echo "expected exactly one target BLS entry under /boot/loader/entries, found ${#candidates[@]}:" >&2
    printf '  %s\n' "${candidates[@]}" >&2
    echo "set RT_BLS_ID explicitly to disambiguate (id = the entry's filename, without .conf)" >&2
    exit 1
  fi
  entry_file="${candidates[0]}"
  bls_id="$(basename "$entry_file" .conf)"
else
  entry_file="/boot/loader/entries/${bls_id}.conf"
fi

[ -f "$entry_file" ] || { echo "no BLS entry file at ${entry_file}" >&2; exit 1; }

# Edit the BLS entry's `options` line in place. Never grubby: the /boot
# btrfs-subvolume path-resolution bug that silently no-ops grubby --set-default
# on Fedora Cloud affects its other path-matching subcommands too, so this
# script edits the entry file directly and sets the default with
# grub2-set-default, which takes the BLS id and needs no path resolution.
for tok in "isolcpus=${isolated_core}" "nohz_full=${isolated_core}" "rcu_nocbs=${isolated_core}" "preempt=full"; do
  key="${tok%%=*}"
  if ! grep -q "^options .*${key}=" "$entry_file"; then
    sed -i "s/^\(options .*\)\$/\1 ${tok}/" "$entry_file"
  fi
done

grub2-set-default "$bls_id"
echo "default boot entry set to ${bls_id} (grub2-set-default, BLS id)"
echo "cmdline on ${entry_file}:"
grep '^options' "$entry_file"
REMOTE
ok "boot default + isolation cmdline set on ${VM}"

step "rebooting ${VM} to apply the isolation boot"
ssh_vm sudo systemctl reboot || true
sleep 5
"$SCRIPT_DIR/lab-ssh.sh" "$VM" --wait || die "${VM} did not come back over lab ssh after reboot"

if [[ "$RT_AVAILABLE" -eq 1 ]]; then run_verify rt; else run_verify stock; fi
