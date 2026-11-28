#!/usr/bin/env bash
# revert-vm.sh — restore a direct-qemu lab guest to a snapshot (default: lab-ready).
#   ./revert-vm.sh lowlat-target                 # revert to "lab-ready"
#   ./revert-vm.sh lowlat-target clean-updated   # revert to a named snapshot
#
# Uses QMP loadvm to roll the running guest back to an internal snapshot taken by
# ./snapshot-vm.sh. Use it to undo a destructive step instead of re-provisioning.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
VM="${1:?usage: revert-vm.sh <vm-name> [snapshot-name]}"
SNAP="${2:-lab-ready}"
reply="$("$SCRIPT_DIR/qmp-send.sh" "$VM" \
  "{\"execute\":\"human-monitor-command\",\"arguments\":{\"command-line\":\"loadvm $SNAP\"}}")"
case "$reply" in
  *'"error"'*) echo "revert failed: $reply" >&2; exit 1 ;;
  *) echo "$VM reverted to snapshot '$SNAP'" ;;
esac
