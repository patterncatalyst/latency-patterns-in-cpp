#!/usr/bin/env bash
# lab-down.sh — gracefully power off the direct-qemu lab guest, keeping its disk.
#   ./lab-down.sh            # ACPI power-off of <prefix>-target
#   FORCE=1 ./lab-down.sh    # hard-kill the qemu process if it ignores ACPI
#
# Does NOT delete anything — the overlay disk survives; bring it back with
# ./lab-up.sh. Use ./destroy-vm.sh to remove the disk too.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
LAB_PREFIX="${LAB_PREFIX:-lowlat}"
CACHE_DIR="${LAB_CACHE:-$HOME/${LAB_PREFIX}-lab}"
VM="${TARGET_VM:-${LAB_PREFIX}-target}"
PIDFILE="$CACHE_DIR/${VM}.pid"

pid="$(cat "$PIDFILE" 2>/dev/null || true)"
if [ -z "$pid" ] || ! kill -0 "$pid" 2>/dev/null; then
  echo "$VM not running"
  exit 0
fi

echo "requesting ACPI power-off of $VM ..."
"$SCRIPT_DIR/qmp-send.sh" "$VM" system_powerdown >/dev/null 2>&1 || true

echo "waiting up to 60s for graceful shutdown ..."
for _ in $(seq 1 120); do kill -0 "$pid" 2>/dev/null || break; sleep 0.5; done

if kill -0 "$pid" 2>/dev/null; then
  if [ "${FORCE:-0}" = "1" ]; then
    echo "forcing off $VM"; kill "$pid" 2>/dev/null || true; sleep 1; kill -9 "$pid" 2>/dev/null || true
  else
    echo "WARNING: $VM still running (guest ignored ACPI). Re-run with FORCE=1." >&2
    exit 1
  fi
fi
echo "$VM is down (disk preserved; ./lab-up.sh to restart)"
