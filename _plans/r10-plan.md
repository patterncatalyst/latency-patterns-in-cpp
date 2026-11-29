---
name: r10 plan — inter-VM shared-memory IPC appendix (measured)
layout: plan
---

# r10 plan — Appendix A: inter-VM shared-memory IPC (measured)

First v2 iteration. This consciously OPENS v2: it moves "internode colocation /
kernel-bypass transport" from the deferred backlog to in-progress, because the
measurement IS possible on this host after all (two throwaway KVM guests sharing
an ivshmem device backed by /dev/shm, no host change, no sudo). Relay checkpoint.

## Scope note (surfaced)
CLAUDE.md "Scope discipline" and `_plans/v1-outline.md` freeze v1 at 12 chapters
and defer this to v2 "deferred, not built". r10 is the deliberate start of v2.
Step 1 updates the v2-backlog note (item moves to "in progress, r10") and adds an
"Appendices" part. v1 content (Ch0-Ch11) stays frozen and untouched; frozen
`examples/_lib` + `examples/common` stay frozen.

## Hard-constraint fit (why this is buildable here, unlike RDMA)
- ivshmem backing is a `/dev/shm` `memory-backend-file` (tmpfs, 1777, 31G free),
  NOT host HugePages. No host kernel/sysctl/boot change; no sudo on the host.
- Both guests run `qemu-system-x86_64` directly as the user (r06 lab pattern),
  `/dev/kvm` is 0666. HugePages, if shown at all, are configured INSIDE a guest.
- "RHEL-RT guest" from the source spec becomes a Fedora guest (optionally
  PREEMPT_RT via @kernel-vanilla/stable COPR), no subscription (OSS policy).
- Every number is MEASURED in-lab and reported as a VM-shaped distribution,
  non-comparable to bare metal. The vendor "sub-microsecond" table is NOT
  reproduced.

## Measured lanes (the honest comparison)
Three ways to move a parcel-handoff record between a VM and its neighbour/host,
each measured as a distribution (p50/p99/p99.9 + histogram), one-way or
round-trip stated per lane:
1. **ivshmem-plain** (headline): two guests share one PCI BAR backed by a
   /dev/shm file; a lock-free SPSC ring in that shared region; producer in guest
   A timestamps, consumer in guest B reads. True zero-copy, zero-syscall path.
2. **virtio-vsock**: AF_VSOCK socket, guest <-> host (the standard vsock
   topology; guest-to-guest vsock needs host relay, stated as a caveat). The
   zero-config socket baseline, with its copy + syscall cost.
3. **virtio-fs over tmpfs**: a host tmpfs shared into a guest via virtiofsd;
   write-record + poll. The file-API path, VFS overhead included.
Topologies differ (guest-guest vs guest-host vs shared FS), so the comparison is
a latency LADDER with each lane's topology labelled, not a single-axis race. The
teaching point: shared memory removes the kernel from the data path; a socket and
a filesystem do not.

Coverage in prose: ivshmem-plain (raw, polling / lock-free ring),
ivshmem-doorbell (MSI-X interrupts, and why an RT core prefers polling over
doorbell IRQ jitter), virtio-fs/DAX, virtio-vsock. DPDK vhost-user = a short
"where this goes next" paragraph, not a measured lane (heavy dep).

## Steps
0. Scope docs: update v1-outline v2-backlog note; add "Appendices" part
   (`_parts/`), order after "Scaling and the Host".
1. **Feasibility spike (premise probe, gated checkpoint).** Extend the lab to boot
   TWO guests sharing `-object memory-backend-file,mem-path=/dev/shm/<prefix>-ivshmem,
   share=on` + `-device ivshmem-plain,memdev=...`. Confirm BOTH guests enumerate
   the ivshmem PCI device and can mmap BAR2 (via sysfs `resource2`, or
   `uio_pci_generic` in-guest) and see each other's writes (writer sets a
   sentinel, reader observes it). Confirm vsock guest<->host and a virtiofs tmpfs
   mount. Record the measured round-trip of a trivial ping in `_plans/premise-probe.md`.
   If the spike fails, STOP and report (do not build the harness on a guess).
2. Lab scripts (new, shellcheck-clean, host-id scrubbed): `provision-pair.sh`
   (two overlays + seeds + one shared ivshmem backing file), `pair-up.sh`,
   `pair-down.sh`, `pair-ssh.sh <a|b>`; reuse r06's key/QMP/pidfile machinery.
   cloud-init adds nothing privileged beyond the benchmark's build deps.
3. C++23 example `examples/12-inter-vm-ipc/cpp/`: the shared-ring transport
   (ivshmem BAR mmap + lock-free SPSC, idiomatic atomics/acquire-release), a
   vsock lane, a virtio-fs lane, a harness that emits the same p50/p99/p99.9 +
   histogram shape the book uses, built static (runs on the guest's glibc).
   GoogleTest for the ring logic (host-runnable, no VM needed for the unit tests).
4. `demo.sh`: build, provision the pair, run each lane in the guests, collect
   `results/*.txt` (profile-labelled: 2x 2-vCPU KVM guests, VM-shaped).
5. Paired diagram `assets/diagrams/inter-vm-ipc-paths.{svg,excalidraw}` (the three
   data paths: shared BAR vs host-mediated socket vs shared FS) via
   lgtm-diagram-generator; catalogue it in assets/diagrams/README.md.
6. `_docs/12-appendix-inter-vm-ipc.md` (part "Appendices"): the house pattern
   layout, real measured numbers from results, VM caveat, ivshmem-doorbell + DPDK
   prose, no reader-facing verification footer (bank in _plans/verification-log.md).
   `## Build, run, observe` with the pair-lab workflow. Bibliography rows for the
   qemu ivshmem spec, virtio-fs, and vsock docs.
7. Example `README.md` (pair-lab workflow). Opus validate: claims audit (every
   number from results), voice 0 ban-tier, idiomatic review, validate.py PASS,
   host-id scrub (no owner/host leak in new scripts, cloud-init, or results).
8. Ship via lgtm-github (gated push): branch release/r10 -> PR -> CI -> squash ->
   tag r10.x -> notes-only release -> verify Pages.

## Acceptance criteria
- Two guests boot and share the ivshmem region (spike proven, recorded).
- `examples/12-inter-vm-ipc` builds clean (Clang/CMake/Conan), GoogleTest green
  for the ring logic; ASan/UBSan clean; TSan green for the ring.
- Three lanes produce profile-labelled distributions in `results/`; appendix
  numbers are copied from them; VM-shaped + non-comparable stated; no mean as a
  reported latency.
- Lab scripts shellcheck-clean; no sudo; no host kernel/sysctl/boot/package
  change; ivshmem backing under /dev/shm; host-id scrub clean (validate.py PASS).
- Appendix renders under a new "Appendices" part; paired diagram exists and is
  catalogued; no reader-facing verification footer; voice 0 ban-tier; idiomatic.
- `_lib`/`common` unchanged; v1 chapters Ch0-Ch11 untouched.

## Risks
- ivshmem BAR mmap in-guest needs the right path (sysfs resource2 vs uio) ->
  the spike resolves which, before the harness is written.
- Guest-to-guest vsock not native -> vsock lane is guest<->host, topology
  labelled; do not claim guest-to-guest for vsock.
- Two guests' scheduling on the host adds jitter -> that is the point (VM-shaped);
  pin each guest's vCPUs if needed, label it.
- Measuring across two guests' clocks (one-way latency needs a shared time base)
  -> use the shared ivshmem region itself for a round-trip (single guest's clock)
  rather than comparing two guests' CLOCK_MONOTONIC; state the method.
- Scope creep into RDMA (r11) -> ivshmem + vsock + virtio-fs only; RDMA stays r11.
