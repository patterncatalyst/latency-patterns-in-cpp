#!/usr/bin/env bash
# tune-vm.sh — tune a lowlat lab guest for Chapter 10 ("taming the host").
#
# Ensures the realtime kernel and realtime-tests (cyclictest) are installed,
# sets the realtime kernel as the default boot entry BY BLS ENTRY ID, appends
# kernel cmdline isolation params for one chosen isolated vCPU, reboots, and
# verifies the boot took.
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
#   ISOLATED_CORE      vCPU index to isolate (default: last vCPU, nproc - 1)
#   RT_KERNEL_COPR      COPR providing kernel-rt (default: @kernel-vanilla/stable —
#                       Fedora ships no kernel-rt in its base/updates repos;
#                       confirmed via `dnf search`/`dnf provides` on the host,
#                       2026-11-27. This COPR is occasionally genuinely empty
#                       for a given release; the install step below fails
#                       loud rather than silently skipping it)
#   RT_KERNEL_PACKAGES  space-separated kernel-rt package names to install
#   RT_BLS_ID           skip BLS-entry auto-detection, use this id verbatim
#   WAIT_TRIES          ssh-over-vsock reboot-wait retries (default: 60, see
#                       lab-ssh.sh)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

RT_KERNEL_COPR="${RT_KERNEL_COPR:-@kernel-vanilla/stable}"
RT_KERNEL_PACKAGES="${RT_KERNEL_PACKAGES:-kernel-rt kernel-rt-core kernel-rt-modules kernel-rt-modules-extra}"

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

run_verify() {
  step "verifying realtime kernel + isolation on ${VM}"
  if ssh_vm bash -s -- "${ISOLATED_CORE}" <<'REMOTE'
set -euo pipefail
isolated_core="$1"
fail=0

krel="$(uname -r)"
kver="$(uname -v)"
echo "kernel: ${krel} (${kver})"

if printf '%s' "$kver" | grep -qi 'PREEMPT_RT'; then
  echo "uname -v: PREEMPT_RT token present"
else
  echo "uname -v: no PREEMPT_RT token" >&2
  fail=1
fi

cfg="/boot/config-${krel}"
if [ -r "$cfg" ] && grep -q '^CONFIG_PREEMPT_RT=y' "$cfg"; then
  echo "CONFIG_PREEMPT_RT=y confirmed in ${cfg}"
else
  echo "CONFIG_PREEMPT_RT=y NOT found in ${cfg}" >&2
  fail=1
fi

cmdline=" $(cat /proc/cmdline) "
for tok in "isolcpus=${isolated_core}" "nohz_full=${isolated_core}" "rcu_nocbs=${isolated_core}"; do
  case "$cmdline" in
    *" ${tok} "*) echo "cmdline token present: ${tok}" ;;
    *)
      echo "cmdline token MISSING: ${tok}" >&2
      fail=1
      ;;
  esac
done

if [ "$fail" -ne 0 ]; then
  echo "VERIFY: FAILED -- the realtime kernel / isolation boot did not take" >&2
  exit 1
fi
echo "VERIFY: PASSED"
REMOTE
  then
    ok "verify passed on ${VM} (isolated core ${ISOLATED_CORE})"
  else
    die "verify FAILED on ${VM} -- see output above. The guest is likely still on its stock kernel/cmdline; do not trust any cyclictest run until this passes."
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
  run_verify
  exit 0
fi

step "ensuring realtime kernel + realtime-tests are installed on ${VM}"
ssh_vm sudo bash -s -- "${RT_KERNEL_COPR}" "${RT_KERNEL_PACKAGES}" <<'REMOTE'
set -euo pipefail
copr="$1"
pkgs="$2"

if ! rpm -q kernel-rt-core >/dev/null 2>&1; then
  echo "kernel-rt-core not present; enabling ${copr} and installing: ${pkgs}"
  dnf -y copr enable "$copr"
  # shellcheck disable=SC2086  # $pkgs is a deliberate space-separated package list
  dnf -y --setopt=allow_vendor_change=1 install $pkgs
fi
rpm -q kernel-rt-core >/dev/null 2>&1 \
  || { echo "kernel-rt-core still missing after installing from ${copr} -- see dnf output above" >&2; exit 1; }

if ! rpm -q realtime-tests >/dev/null 2>&1; then
  dnf -y install realtime-tests
fi
command -v cyclictest >/dev/null 2>&1 \
  || { echo "cyclictest still missing after installing realtime-tests" >&2; exit 1; }

echo "confirmed: kernel-rt-core and realtime-tests (cyclictest) present"
REMOTE
ok "realtime kernel + realtime-tests present on ${VM}"

step "setting the realtime kernel as default boot entry (by BLS id) and appending isolation cmdline"
ssh_vm sudo bash -s -- "${ISOLATED_CORE}" "${RT_BLS_ID:-}" <<'REMOTE'
set -euo pipefail
isolated_core="$1"
bls_id="$2"

if [ -z "$bls_id" ]; then
  mapfile -t candidates < <(
    for f in /boot/loader/entries/*.conf; do
      [ -f "$f" ] || continue
      case "$f" in
        *rescue*) continue ;;
      esac
      grep -qiE '(^|[^a-z0-9])rt([.+_-]|[^a-z0-9]|$)' "$f" && printf '%s\n' "$f"
    done
  )
  if [ "${#candidates[@]}" -ne 1 ]; then
    echo "expected exactly one realtime BLS entry under /boot/loader/entries, found ${#candidates[@]}:" >&2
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

# Append isolation cmdline params directly to this entry's `options` line.
# Not grubby --update-kernel/--args either: the same /boot btrfs-subvolume
# path-resolution bug that silently no-ops `grubby --set-default` on Fedora
# Cloud affects grubby's other path-matching subcommands too, so this script
# never calls grubby at all -- it edits the BLS entry file in place and sets
# the default with grub2-set-default, which takes the BLS id directly and
# does not depend on grubby's path resolution.
for tok in "isolcpus=${isolated_core}" "nohz_full=${isolated_core}" "rcu_nocbs=${isolated_core}"; do
  key="${tok%%=*}"
  if ! grep -q "^options .*${key}=" "$entry_file"; then
    sed -i "s/^\(options .*\)\$/\1 ${tok}/" "$entry_file"
  fi
done

grub2-set-default "$bls_id"
echo "default boot entry set to ${bls_id} (grub2-set-default, BLS id -- never grubby --set-default)"
echo "cmdline on ${entry_file}:"
grep '^options' "$entry_file"
REMOTE
ok "boot default + isolation cmdline set on ${VM}"

step "rebooting ${VM} to boot the realtime kernel"
ssh_vm sudo systemctl reboot || true
sleep 5
"$SCRIPT_DIR/lab-ssh.sh" "$VM" --wait || die "${VM} did not come back over lab ssh after reboot"

run_verify
