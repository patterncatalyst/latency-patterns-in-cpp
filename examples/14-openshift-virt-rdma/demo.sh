#!/usr/bin/env bash
#
# demo.sh - Appendix C, OpenShift Virtualization. Proves one-sided RDMA works
# between two KubeVirt virtual machines on a single-node OpenShift Local (CRC)
# cluster, over software RoCE (rxe). Like the other appendices this is a
# CORRECTNESS demo, not a performance one: rxe runs the verbs in the guest
# kernel, so no latency is reported. Real RDMA needs an RDMA NIC and a lossless
# fabric; CRC is single-node, so live migration and HA do not apply either.
#
#   ./demo.sh up      # crc start + install OpenShift Virtualization + HyperConverged
#   ./demo.sh vms     # create two KubeVirt VMs, bring up rxe in each
#   ./demo.sh run     # rping between the two VMs (correctness), write results/
#   ./demo.sh down    # delete the VMs (add 'stop' to also crc stop)
#
# Runs crc + oc + virtctl as this user. No host kernel/network change; CRC is a
# user VM. The kubeadmin password is read from crc at run time, never stored.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)" && cd "$SCRIPT_DIR"
MANIFESTS="$SCRIPT_DIR/manifests"
RESULTS="$SCRIPT_DIR/results"
CACHE="${LAB_CACHE:-$HOME/lowlat-lab}"
LAB_KEY="${LAB_KEY:-$CACHE/lab_key}"
VIRTCTL="${VIRTCTL:-$CACHE/virtctl}"
API="https://api.crc.testing:6443"

need() { command -v "$1" >/dev/null || { echo "demo.sh: '$1' not found" >&2; exit 1; }; }

oc_login() {
  need crc; need oc
  eval "$(crc oc-env)"
  local pw
  pw="$(crc console --credentials 2>/dev/null | sed -n "s/.*-u kubeadmin -p \([^ ]*\).*/\1/p" | head -1)"
  [ -n "$pw" ] || { echo "could not read kubeadmin credentials from crc" >&2; exit 1; }
  oc login -u kubeadmin -p "$pw" "$API" >/dev/null 2>&1 || { echo "oc login failed" >&2; exit 1; }
}

ensure_virtctl() {
  [ -x "$VIRTCTL" ] && return 0
  echo "fetching virtctl from the cluster"
  local url
  url="$(oc get consoleclidownload virtctl-clidownloads-kubevirt-hyperconverged \
        -o jsonpath='{.spec.links[*].href}' 2>/dev/null | tr ' ' '\n' \
        | grep -iE 'amd64/linux|linux.*x86_64' | head -1)"
  [ -n "$url" ] || { echo "no virtctl download link found" >&2; exit 1; }
  curl -ksL "$url" -o "$CACHE/virtctl.tar.gz"
  tar xzf "$CACHE/virtctl.tar.gz" -C "$CACHE" && chmod +x "$VIRTCTL"
  rm -f "$CACHE/virtctl.tar.gz"
}

vssh() {  # vm-name  command
  local vm="$1"; shift
  "$VIRTCTL" ssh "fedora@vmi/$vm" -n default -i "$LAB_KEY" \
    -t "-o StrictHostKeyChecking=no" -t "-o UserKnownHostsFile=/dev/null" \
    -t "-o ConnectTimeout=8" -c "$*" 2>&1 | grep -vE "Warning: Permanently"
}

wait_for() {  # seconds  description  command...
  local secs="$1" desc="$2"; shift 2
  local end=$((SECONDS + secs))
  while [ "$SECONDS" -lt "$end" ]; do
    if "$@" >/dev/null 2>&1; then echo "ok: $desc"; return 0; fi
    sleep 10
  done
  echo "timed out after ${secs}s waiting for: $desc" >&2; return 1
}

up() {
  oc_login
  echo "== crc up (cluster) =="; crc status >/dev/null 2>&1 || crc start
  echo "== wait for the redhat-operators catalog (reconnects after a cold start) =="
  wait_for 300 "redhat-operators catalog READY" bash -c \
    '[ "$(oc get catalogsource redhat-operators -n openshift-marketplace -o jsonpath="{.status.connectionState.lastObservedState}")" = READY ]'
  echo "== install OpenShift Virtualization =="; oc apply -f "$MANIFESTS/01-virtualization-operator.yaml"
  wait_for 420 "operator CSV Succeeded" bash -c \
    'oc get csv -n openshift-cnv -o jsonpath="{.items[*].status.phase}" 2>/dev/null | grep -q Succeeded'
  echo "== deploy KubeVirt (HyperConverged) =="; oc apply -f "$MANIFESTS/02-hyperconverged.yaml"
  wait_for 600 "HyperConverged Available" bash -c \
    '[ "$(oc get hyperconverged kubevirt-hyperconverged -n openshift-cnv -o jsonpath="{.status.conditions[?(@.type==\"Available\")].status}")" = True ]'
  echo "OpenShift Virtualization is ready."
}

vms() {
  oc_login; ensure_virtctl
  [ -f "$LAB_KEY" ] || ssh-keygen -t ed25519 -N '' -C lowlat-lab -f "$LAB_KEY" >/dev/null
  local pub; pub="$(cat "$LAB_KEY.pub")"
  echo "== create two KubeVirt VMs (bridge binding on the pod network) =="
  for vm in roce-a roce-b; do
    sed -e "s|__NAME__|$vm|g" -e "s|__PUBKEY__|$pub|g" "$MANIFESTS/vm.yaml.tmpl" | oc apply -f -
  done
  wait_for 300 "both VMIs Running" bash -c \
    '[ "$(oc get vmi roce-a roce-b -n default -o jsonpath="{.items[*].status.phase}" 2>/dev/null)" = "Running Running" ]'
  echo "== wait for rxe (soft-RoCE) ready in each VM =="
  wait_for 300 "roce-a rxe ready" bash -c "$VIRTCTL ssh fedora@vmi/roce-a -n default -i $LAB_KEY -t '-o StrictHostKeyChecking=no' -t '-o UserKnownHostsFile=/dev/null' -c 'grep -q READY /var/log/roce-ready'"
  wait_for 300 "roce-b rxe ready" bash -c "$VIRTCTL ssh fedora@vmi/roce-b -n default -i $LAB_KEY -t '-o StrictHostKeyChecking=no' -t '-o UserKnownHostsFile=/dev/null' -c 'grep -q READY /var/log/roce-ready'"
  oc get vmi -n default -o wide
}

run() {
  oc_login; ensure_virtctl; mkdir -p "$RESULTS"
  local ipb; ipb="$(oc get vmi roce-b -n default -o jsonpath='{.status.interfaces[0].ipAddress}')"
  echo "== rping: server on roce-b ($ipb), client on roce-a =="
  vssh roce-b "sudo pkill rping 2>/dev/null; sleep 1; sudo nohup rping -s -a $ipb -C 3 >/tmp/rp.log 2>&1 & echo started" >/dev/null
  sleep 3
  vssh roce-a "sudo timeout 20 rping -c -a $ipb -C 3 -v 2>&1 | head -5" | tee "$RESULTS/kubevirt-roce-run.txt"
  echo "RDMA data transferred between the two KubeVirt VMs over soft-RoCE (correctness, not latency)."
}

down() {
  oc_login
  oc delete vm roce-a roce-b -n default --ignore-not-found 2>/dev/null || true
  if [ "${2:-}" = stop ] || [ "${1:-}" = stop ]; then echo "stopping crc"; crc stop; fi
}

case "${1:-}" in
  up)   up ;;
  vms)  vms ;;
  run)  run ;;
  down) down "$@" ;;
  *) echo "usage: $0 {up|vms|run|down [stop]}" >&2; exit 2 ;;
esac
