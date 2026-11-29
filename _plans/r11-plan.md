---
name: r11 plan — cross-host RDMA appendix (conceptual + soft-RoCE functional demo)
layout: plan
---

# r11 plan — Appendix B: remote memory across hosts (RDMA)

Second v2 appendix. CONCEPTUAL by necessity, with a soft-RoCE FUNCTIONAL demo.
There is NO performance lane and there are NO latency numbers: this host has no
RDMA NIC, no second physical host, and SR-IOV VF passthrough + PFC/ETS/DCB +
a ToR switch are all host and physical-fabric changes the project forbids. The
vendor "sub-microsecond, zero-CPU" figures are described as what the hardware
path delivers, never presented as something measured here. Relay checkpoint.

## What this appendix is
When the two endpoints sit on different physical hosts, true shared memory is
gone; the closest equivalent is one-sided remote memory access over RDMA. This
appendix explains that architecture and proves the verbs flow works with a
software RoCE (rxe) demo, while being explicit that rxe's latency is a
kernel-software artifact and not representative of real RDMA (the source spec
itself says never use rxe for a real-time path).

## Conceptual content (the bulk)
- One-sided verbs: `ibv_reg_mr` pins pages and yields an rkey + virtual address;
  the peers exchange rkeys at setup; then `ibv_post_send` with
  `IBV_WR_RDMA_WRITE`/`IBV_WR_RDMA_READ` moves bytes straight into the remote
  buffer with the remote CPU bypassed (no interrupt, no context switch, no OS
  jitter on the remote side).
- Passthrough: SR-IOV Virtual Functions bound to vfio-pci, handed to a guest so
  it drives the NIC's queue pairs directly; why paravirtual virtio-net or
  software RoCE (rxe) is the wrong choice for a real RT workload.
- Transport: RoCEv2 (Ethernet) as the common case, InfiniBand named as the
  alternative; RoCEv2 maps a Service Level to an 802.1p PCP / IP DSCP.
- Lossless fabric + priority QoS: PFC (802.1Qbb) pauses one priority, ETS
  (802.1Qaz) guarantees per-class bandwidth; a high-priority QP for RT traffic
  versus a bulk QP; VF rate limiting at the hypervisor.
- Software tiers: libibverbs/librdmacm (lowest), libfabric/UCX (mid), SMC-R
  (transparent over AF_INET sockets, in-kernel). When to reach for each.
- Forward pointer to Appendix C (r12): the same architecture on OpenShift
  Virtualization / KubeVirt, and the open investigation into running it on CRC.

## Soft-RoCE functional demo (proves the verbs, not the speed)
- Guest-to-guest L2 link WITHOUT host networking: a qemu `-netdev socket`
  point-to-point link between the two guests' second NICs (the existing SLIRP
  NIC stays for ssh and dnf). Unprivileged, no bridge, no tap, no host change.
- In each guest (cloud-init): `rdma-core` + `libibverbs`/`librdmacm` + the rxe
  kernel module, and gcc + `rdma-core-devel` to build the demo in-guest (keeps
  libibverbs off the repo's own host build).
- Bring up rxe over the private link (`rdma link add ... type rxe netdev <if>`),
  then a minimal one-sided `IBV_WR_RDMA_WRITE`: guest B registers a buffer and
  sends its rkey+addr; guest A writes a known pattern directly into B's buffer;
  B reads its own buffer back and confirms the bytes arrived with its CPU never
  touching the transfer. Output is a correctness result ("bytes matched"), never
  a latency.

## Steps
0. Scope: this is Appendix B; reuse the "Appendices" part.
1. SPIKE (premise probe): extend the lab with a guest-to-guest socket NIC; in the
   guests install rdma-core + rxe, bring up a soft-RoCE device, and run a
   one-sided RDMA_WRITE A->B, confirming the bytes land. If rxe is unavailable in
   the F44 guest kernel or the flow cannot be made to work unprivileged, FALL
   BACK to conceptual-only with illustrative (compile-checked) verbs code, and
   say so. Record the outcome.
2. Lab: provision-roce.sh (or a PAIR_ROCE flag on provision-pair.sh) adding the
   socket NIC + the rdma cloud-init; roce demo runner. shellcheck-clean, no sudo
   on the host, no host change.
3. Demo: examples/13-rdma-remote-memory/ (or under the appendix) with the small
   one-sided RDMA_WRITE C source + an in-guest build + a run script, and a README.
   NO latency output; a correctness check only.
4. Diagram: assets/diagrams/rdma-one-sided-write.{svg,excalidraw} (one-sided
   write: local NIC DMAs into the remote buffer, remote CPU bypassed; SR-IOV VF
   into the guest; the priority-QoS fabric). Catalogue + gallery.
5. _docs/13-appendix-rdma.md (part "Appendices", order 13, no reader footer):
   the conceptual content above, the demo's "what it proves and what it does not"
   framing, bibliography rows (RDMA verbs / RoCEv2 / SMC-R / libfabric / UCX /
   PFC+ETS / DPDK). "## Build, run, observe" for the soft-RoCE demo.
6. Opus validate: claims audit (no fabricated numbers; the demo reports only a
   correctness result), voice 0 ban-tier, idiomatic for any shipped code,
   validate.py PASS, host-id scrub, jekyll render. Ship as r11 (gated push).

## Acceptance criteria
- Appendix renders under "Appendices"; paired diagram catalogued + in the gallery.
- NO latency/throughput number is presented as measured anywhere in the appendix;
  the rxe demo reports only a byte-correctness result, with the non-representative
  caveat stated.
- If the soft-RoCE demo ships: it builds and runs in the two-guest lab and prints
  a bytes-matched result; scripts shellcheck-clean, no host change, no host sudo.
- If the demo cannot run: the appendix ships conceptual-only with illustrative
  verbs code, and says plainly it was not run here and why.
- validate.py PASS; voice 0 ban-tier; bibliography updated; v1 + prior appendix
  untouched; frozen _lib/common untouched.

## Risks
- rxe not in the F44 guest kernel / rdma-core packaging -> the spike resolves it
  before any appendix prose commits to a runnable demo.
- Guest-to-guest connectivity under SLIRP -> solved by the qemu socket NIC
  (unprivileged point-to-point), not a host bridge.
- Scope drift into real SR-IOV/PFC (impossible here) -> those stay conceptual,
  explicitly labelled "requires RDMA hardware and a second host".
- Over-claiming from rxe numbers -> report NO rxe latency at all; correctness only.
