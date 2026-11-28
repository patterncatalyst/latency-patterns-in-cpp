#!/usr/bin/env bash
# snapshot-vm.sh — capture a named internal snapshot of a direct-qemu lab guest.
#   ./snapshot-vm.sh lowlat-target                 # snapshot named "lab-ready"
#   ./snapshot-vm.sh lowlat-target clean-updated   # a differently-named snapshot
#
# Uses QMP savevm (qcow2 internal snapshot of RAM + disk) so you can revert to a
# known-good state in seconds instead of re-provisioning. Take one after the guest
# is fully provisioned and tooled; revert with ./revert-vm.sh.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
VM="${1:?usage: snapshot-vm.sh <vm-name> [snapshot-name]}"
SNAP="${2:-lab-ready}"
reply="$("$SCRIPT_DIR/qmp-send.sh" "$VM" \
  "{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"savevm $SNAP\"}}")"
case "$reply" in
  *'"error"'*) echo "snapshot failed: $reply" >&2; exit 1 ;;
  *) echo "snapshot '$SNAP' created for $VM" ;;
esac
