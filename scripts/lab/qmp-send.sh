#!/usr/bin/env bash
# qmp-send.sh — send one QMP command to a direct-qemu lab guest and print the reply.
#   ./qmp-send.sh <vm> system_powerdown
#   ./qmp-send.sh <vm> '{"execute":"human-monitor-command","arguments":{"command-line":"savevm lab-ready"}}'
#
# provision-vm.sh starts each guest with -qmp unix:<cache>/<vm>-qmp.sock. This
# connects to that socket, performs the QMP capabilities handshake, sends the
# command (a bare name is wrapped as {"execute":"<name>"}), and prints the reply.
set -euo pipefail
LAB_PREFIX="${LAB_PREFIX:-lowlat}"
CACHE_DIR="${LAB_CACHE:-$HOME/${LAB_PREFIX}-lab}"
VM="${1:?usage: qmp-send.sh <vm> <qmp-command>}"
CMD="${2:?usage: qmp-send.sh <vm> <qmp-command>}"
SOCK="$CACHE_DIR/${VM}-qmp.sock"
[ -S "$SOCK" ] || { echo "no QMP socket at $SOCK (is $VM running?)" >&2; exit 1; }
python3 -I - "$SOCK" "$CMD" <<'PY'
import socket, sys, json
sock_path, cmd = sys.argv[1], sys.argv[2]
payload = cmd if cmd.strip().startswith("{") else json.dumps({"execute": cmd})
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.settimeout(10)
s.connect(sock_path)
f = s.makefile("rwb", buffering=0)
f.readline()                                   # QMP greeting
f.write(b'{"execute":"qmp_capabilities"}\n')
f.readline()                                   # capabilities reply
f.write(payload.encode() + b"\n")
sys.stdout.write(f.readline().decode(errors="replace"))
PY
