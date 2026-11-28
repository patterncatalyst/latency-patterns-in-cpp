#!/usr/bin/env bash
# lab-up.sh — (re)start the direct-qemu lab guest and wait until ssh answers.
#   export LAB_PREFIX=myproject
#   ./lab-up.sh
#
# If the guest's qemu is already running, does nothing but wait for ssh. If it was
# shut down (./lab-down.sh), relaunches it on its existing overlay disk (state
# preserved) via provision-vm.sh RELAUNCH=1. If it was never provisioned, says so.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
LAB_PREFIX="${LAB_PREFIX:-lowlat}"
CACHE_DIR="${LAB_CACHE:-$HOME/${LAB_PREFIX}-lab}"
VM="${TARGET_VM:-${LAB_PREFIX}-target}"
PIDFILE="$CACHE_DIR/${VM}.pid"
OVERLAY="$CACHE_DIR/${VM}.qcow2"

pid="$(cat "$PIDFILE" 2>/dev/null || true)"
if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
  echo "$VM already running (pid $pid)"
elif [ -f "$OVERLAY" ]; then
  echo "relaunching $VM on its existing disk ..."
  RELAUNCH=1 "$SCRIPT_DIR/provision-vm.sh" "$VM"
else
  echo "$VM not provisioned — run: $SCRIPT_DIR/provision-vm.sh $VM" >&2
  exit 1
fi

echo "waiting for ssh ..." >&2
"$SCRIPT_DIR/lab-ssh.sh" "$VM" --wait && echo "$VM: $SCRIPT_DIR/lab-ssh.sh $VM"
