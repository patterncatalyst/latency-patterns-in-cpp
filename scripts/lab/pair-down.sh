#!/usr/bin/env bash
#
# pair-down.sh - stop both guests of the inter-VM IPC pair and remove their
# throwaway disks, seeds, sockets, and the shared ivshmem region.
#
#   ./pair-down.sh            # graceful powerdown, then clean up
#   KEEP_DISKS=1 ./pair-down.sh   # stop but keep the overlays (for a re-launch)
#
# The guests are throwaway; nothing here touches the host.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"

LAB_PREFIX="${LAB_PREFIX:-lowlat}"
CACHE_DIR="${LAB_CACHE:-$HOME/${LAB_PREFIX}-lab}"
SHM_PATH="${SHM_PATH:-/dev/shm/${LAB_PREFIX}-ivshmem}"
VFS_DIR="${VFS_DIR:-/dev/shm/${LAB_PREFIX}-vfs}"

stop_guest() {  # name
  local name="$1"
  local pid="$CACHE_DIR/${name}.pid" qmp="$CACHE_DIR/${name}-qmp.sock"
  if [[ -f "$pid" ]] && kill -0 "$(cat "$pid" 2>/dev/null)" 2>/dev/null; then
    # Prefer a graceful ACPI powerdown over QMP; fall back to a signal.
    if [[ -S "$qmp" ]] && command -v ./qmp-send.sh >/dev/null 2>&1; then
      ./qmp-send.sh "$qmp" system_powerdown >/dev/null 2>&1 || true
    fi
    for _ in $(seq 1 20); do
      kill -0 "$(cat "$pid" 2>/dev/null)" 2>/dev/null || break
      sleep 1
    done
    if kill -0 "$(cat "$pid" 2>/dev/null)" 2>/dev/null; then
      kill "$(cat "$pid")" 2>/dev/null || true
    fi
    echo "stopped $name"
  else
    echo "$name not running"
  fi
  rm -f "$qmp" "$pid"

  # Stop this guest's virtiofsd (if the virtio-fs lane was on) and its socket.
  local vfsd_pid="$CACHE_DIR/${name}-virtiofsd.pid"
  if [[ -f "$vfsd_pid" ]] && kill -0 "$(cat "$vfsd_pid" 2>/dev/null)" 2>/dev/null; then
    kill "$(cat "$vfsd_pid")" 2>/dev/null || true
    echo "stopped virtiofsd for $name"
  fi
  rm -f "$vfsd_pid" "$CACHE_DIR/${name}-virtiofs.sock" "$CACHE_DIR/${name}-virtiofsd.log"

  if [[ "${KEEP_DISKS:-0}" != "1" ]]; then
    rm -f "$CACHE_DIR/${name}.qcow2" "$CACHE_DIR/${name}-seed.img" \
          "$CACHE_DIR/${name}-console.log" "$CACHE_DIR/${name}-user-data" \
          "$CACHE_DIR/${name}-meta-data"
  fi
}

stop_guest "${LAB_PREFIX}-a"
stop_guest "${LAB_PREFIX}-b"
rm -f "$SHM_PATH"
rm -rf "$VFS_DIR"
echo "pair down; shared region $SHM_PATH and virtio-fs dir $VFS_DIR removed"
