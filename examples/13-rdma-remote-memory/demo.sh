#!/usr/bin/env bash
#
# demo.sh - Appendix B, cross-host RDMA. Proves the one-sided RDMA_WRITE verbs
# flow works, over software RoCE (rxe) between two throwaway KVM guests joined by
# a private link. This is a CORRECTNESS demo, not a performance one: rxe runs the
# verbs in the guest kernel, so its timing is a software artifact and is never
# reported. Real RDMA needs an RDMA NIC and a lossless fabric, which this one
# laptop does not have (see the appendix).
#
#   ./demo.sh build       # nothing on the host: the demo compiles in-guest
#   ./demo.sh provision    # boot the two-guest pair with a private socket link
#   ./demo.sh run          # set up rxe, build in-guest, run the RDMA_WRITE, verify
#   ./demo.sh down         # stop the pair and clean up
#
# No sudo on the host, no host change. The in-guest steps use the guest's own
# root (RDMA device setup and verbs access need it); the guests are throwaway.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
LAB="$REPO_ROOT/scripts/lab"
RESULTS="$SCRIPT_DIR/results"

# Link addresses: RFC 5737 documentation range (TEST-NET-2). The guest-to-guest
# link is isolated, so any unused subnet works; using a documentation range keeps
# the scripts free of anything that looks like a real host's addressing.
IP_A="${IP_A:-198.51.100.1}"; IP_B="${IP_B:-198.51.100.2}"

ssh_a() { "$LAB/pair-ssh.sh" a "$@"; }
ssh_b() { "$LAB/pair-ssh.sh" b "$@"; }
ship() {  # file [dest-subdir] -> both guests' home (optionally under a subdir)
  local f="$1" sub="${2:-}"
  local cache="${LAB_CACHE:-$HOME/${LAB_PREFIX:-lowlat}-lab}" key
  key="$cache/lab_key"
  local opts=(-i "$key" -o IdentitiesOnly=yes -o IdentityAgent=none
              -o StrictHostKeyChecking=no -o UserKnownHostsFile="$cache/known_hosts")
  local base dest
  base="$(basename "$f")"
  dest="/home/fedora/${sub:+$sub/}$base"
  if [ -n "$sub" ]; then ssh_a "mkdir -p $sub"; ssh_b "mkdir -p $sub"; fi
  scp "${opts[@]}" -P "${PORT_A:-2222}" "$f" "fedora@127.0.0.1:$dest" >/dev/null
  scp "${opts[@]}" -P "${PORT_B:-2223}" "$f" "fedora@127.0.0.1:$dest" >/dev/null
}

# Bring up a soft-RoCE device on the private-link NIC in one guest. The IP must be
# set persistently with nmcli: a manual `ip addr add` is wiped by NetworkManager,
# which leaves rxe with no IPv4 GID and rdma_cm then cannot bind the address.
setup_rxe() {  # a|b  ip
  local who="$1" ip="$2"
  "$LAB/pair-ssh.sh" "$who" "
    slirp=\$(ip -o -4 addr show scope global | awk '\$4 ~ /^10\\.0\\.2\\./{print \$2; exit}');
    iface=\$(ip -o link show | awk -F': ' '\$2 ~ /^(en|eth)/{print \$2}' | grep -vx \"\$slirp\" | head -1);
    [ -z \"\$iface\" ] && { echo 'no private-link NIC found'; exit 1; };
    sudo nmcli con delete roce >/dev/null 2>&1 || true;
    sudo nmcli con add type ethernet ifname \$iface con-name roce ipv4.method manual ipv4.addresses ${ip}/24 ipv6.method disabled >/dev/null;
    sudo nmcli con up roce >/dev/null;
    sudo modprobe rdma_rxe;
    sudo rdma link delete rxe0 >/dev/null 2>&1 || true;
    sudo rdma link add rxe0 type rxe netdev \$iface;
    echo \"\$who: rxe0 on \$iface, ip ${ip}\"; rdma link show 2>/dev/null | head -1"
}

build() { echo "nothing to build on the host: rdma_write_demo.cpp compiles in-guest (see run)"; }

provision() {
  "$LAB/provision-roce.sh"
  ssh_a --wait; ssh_b --wait
  echo "waiting for cloud-init rdma install (lab-ready)..."
  for _ in $(seq 1 60); do
    ssh_a "grep -q 'lab-ready: READY' /var/log/lab-ready 2>/dev/null" && \
    ssh_b "grep -q 'lab-ready: READY' /var/log/lab-ready 2>/dev/null" && { echo "both guests rdma-ready"; return 0; }
    sleep 5
  done
  echo "guests did not report rdma-ready in time; check /var/log/lab-rdma-install.log" >&2; return 1
}

run() {
  mkdir -p "$RESULTS"
  echo "== set up soft-RoCE on both guests =="
  setup_rxe a "$IP_A"; setup_rxe b "$IP_B"
  echo "== ship + build the demo in each guest =="
  ship "$SCRIPT_DIR/cpp/rdma_write_demo.cpp"; ship "$SCRIPT_DIR/Makefile"
  ship "$SCRIPT_DIR/cpp/include/ch13/rdma_pattern.hpp" ch13
  ssh_a "make -s >/dev/null && echo A-built"; ssh_b "make -s >/dev/null && echo B-built"
  echo "== run: server on B, one-sided RDMA_WRITE from client on A =="
  # Both sides are wrapped in `timeout` so a failed handshake can never hang the
  # demo: the server blocks on accept() until a client connects, so without a
  # bound it would wait forever if the client side fails.
  ssh_b "sudo pkill rdma_write_demo 2>/dev/null; sleep 1; sudo timeout 60 ./rdma_write_demo server ${IP_B} >/tmp/rdma-server.log 2>&1" & local sb=$!
  sleep 3
  ssh_a "sudo timeout 30 ./rdma_write_demo client ${IP_B}" | tee "$RESULTS/rdma-write-client.txt"
  wait "$sb" 2>/dev/null || true
  ssh_b "cat /tmp/rdma-server.log" | tee "$RESULTS/rdma-write-server.txt"
  echo "look for the bytes-matched confirmation above (correctness, not latency)"
}

down() { "$LAB/pair-down.sh"; }

case "${1:-build}" in
  build)     build ;;
  provision) provision ;;
  run)       run ;;
  down)      down ;;
  *) echo "usage: $0 {build|provision|run|down}" >&2; exit 2 ;;
esac
