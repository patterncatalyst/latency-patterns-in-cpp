#!/usr/bin/env bash
#
# pair-ssh.sh - ssh into one guest of the inter-VM IPC pair.
#
#   ./pair-ssh.sh a                 # interactive shell on guest A
#   ./pair-ssh.sh b uname -r        # run a command on guest B
#   ./pair-ssh.sh a --wait          # block until A answers ssh (then exit 0)
#
# Uses the dedicated passphrase-less lab key only (IdentitiesOnly, no agent), so
# the host's gcr-ssh-agent never gets asked to sign. See provision-pair.sh.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"

LAB_PREFIX="${LAB_PREFIX:-lowlat}"
CACHE_DIR="${LAB_CACHE:-$HOME/${LAB_PREFIX}-lab}"
LAB_KEY="${LAB_KEY:-$CACHE_DIR/lab_key}"
PORT_A="${PORT_A:-2222}"; PORT_B="${PORT_B:-2223}"

which="${1:?usage: pair-ssh.sh <a|b> [--wait | command...]}"; shift || true
case "$which" in
  a) port="$PORT_A" ;;
  b) port="$PORT_B" ;;
  *) echo "first arg must be 'a' or 'b'" >&2; exit 2 ;;
esac

ssh_opts=(
  -i "$LAB_KEY"
  -o IdentitiesOnly=yes
  -o IdentityAgent=none
  -o StrictHostKeyChecking=no
  -o UserKnownHostsFile="$CACHE_DIR/known_hosts"
  -o ConnectTimeout=5
  -p "$port"
)

if [[ "${1:-}" == "--wait" ]]; then
  for _ in $(seq 1 60); do
    if ssh "${ssh_opts[@]}" fedora@127.0.0.1 true 2>/dev/null; then
      echo "guest $which ready (ssh 127.0.0.1:$port)"; exit 0
    fi
    sleep 5
  done
  echo "guest $which did not answer ssh in time" >&2; exit 1
fi

exec ssh "${ssh_opts[@]}" fedora@127.0.0.1 "$@"
