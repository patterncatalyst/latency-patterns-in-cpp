#!/usr/bin/env bash
# destroy-vm.sh — tear a direct-qemu lab guest all the way down, disks included.
#   ./destroy-vm.sh lowlat-target
#
# Kills the guest's qemu process (from its pidfile) and removes its overlay disk,
# cloud-init seed, console log, QMP socket, and pidfile. The shared base image is
# kept (re-provision is cheap). No sudo; nothing outside the lab cache dir.
set -euo pipefail
LAB_PREFIX="${LAB_PREFIX:-lowlat}"
CACHE_DIR="${LAB_CACHE:-$HOME/${LAB_PREFIX}-lab}"
SSH_FWD_PORT="${SSH_FWD_PORT:-2222}"
VM="${1:?usage: destroy-vm.sh <vm-name>}"
PIDFILE="$CACHE_DIR/${VM}.pid"

if [ -f "$PIDFILE" ]; then
  pid="$(cat "$PIDFILE" 2>/dev/null || true)"
  if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
    kill "$pid" 2>/dev/null || true
    for _ in $(seq 1 20); do kill -0 "$pid" 2>/dev/null || break; sleep 0.5; done
    kill -9 "$pid" 2>/dev/null || true
  fi
fi
# Belt and suspenders: any stray qemu for this exact guest name.
pkill -f "qemu-system-x86_64 -name $VM " 2>/dev/null || true

rm -f "$CACHE_DIR/${VM}.qcow2" "$CACHE_DIR/${VM}-seed.img" \
      "$CACHE_DIR/${VM}-console.log" "$CACHE_DIR/${VM}-qmp.sock" "$PIDFILE"
ssh-keygen -q -f "$CACHE_DIR/known_hosts" -R "[127.0.0.1]:${SSH_FWD_PORT}" >/dev/null 2>&1 || true
echo "destroyed $VM"
