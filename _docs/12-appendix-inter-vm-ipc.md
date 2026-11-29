---
title: "Appendix A: sharing memory between virtual machines"
order: 12
part: "Appendices"
description: "A parcel-handoff record measured crossing between two throwaway KVM guests three ways, shared memory, a vsock socket, and a shared virtio-fs directory, as a latency ladder spanning three orders of magnitude."
duration: 30 minutes
---

## Learning objectives

By the end of this appendix you can:

- Name the three ways two guests on one host can hand a record to each
  other: a shared PCI memory region, a socket, and a shared filesystem.
- Explain why an unprivileged lab backs ivshmem with a `/dev/shm` file
  instead of host HugePages, and what that choice still delivers.
- Read a round trip measured on the client's own `steady_clock` and say
  why the one-way figure beside it is reported as half the round trip
  and labelled as derived, never as something measured directly.
- Say why a latency-sensitive core polls a shared ring instead of taking
  an interrupt, even when the interrupt would mean less CPU spent
  waiting.
- Place ivshmem, vsock, and virtio-fs on one latency ladder and match
  each to the job it actually fits.

## Diagram

{% include excalidraw.html file="inter-vm-ipc-paths" alt="Two KVM guest boxes on one host. Three paths connect them: a shared PCI BAR backed by a /dev/shm file with a lock-free ring inside it, drawn as the shortest, most direct path; a vsock socket from guest A to a host echo and back, routed through the kernel; and a shared virtiofs directory, routed through two virtiofsd processes on the host, drawn as the longest path." caption="Figure A.1: Three paths between the same two guests: a shared memory region with no kernel and no host process in the data path, a vsock socket through the kernel, and a shared virtio-fs directory through two virtiofsd round trips." %}

## Why this matters

Every chapter so far measured scan-to-divert inside one box: one process,
one set of cores, one memory space. A sortation line rarely stays that
contained. The scanner that reads a parcel's barcode and the service that
decides its chute often run as separate guests on the same physical host,
split apart for isolation, for patching on different schedules, or
because one of them came from a vendor image neither team wants to
touch. The decide step still has a deadline. Crossing a VM boundary to
reach it is not free, and the three ways to cross it do not cost the
same.

This appendix measures that crossing directly: one small parcel-handoff
record, sent from a client guest and echoed back, over a shared memory
region, over a socket, and over a shared file, each timed the same way.
The ladder between them is the finding. CLAUDE.md's "Never change the
development host" rule still applies here exactly as it does throughout
this guide: nothing in this lab touches the host's kernel, boot
parameters, or `sudo`. Two throwaway Fedora KVM guests are booted
directly with `qemu-system-x86_64` as an unprivileged user, no libvirt,
no sudo on the host, no host change. The source material this appendix
draws its topic from assumes a RHEL real-time guest; this lab runs plain
Fedora with no subscription, so there is no `kernel-rt` dependency
anywhere in it.

## The setup

Two guests, named A and B, boot from the same qemu invocation pattern
"Taming the host" uses for its own disposable lab, with three devices
added to let them talk to each other and to the host:

- **One ivshmem-plain PCI device**, `-device ivshmem-plain`, backed by a
  file in `/dev/shm`. The host rule rules out host HugePages for this
  lab; `/dev/shm` is a `tmpfs`, world-writable here, and ivshmem-plain
  asks nothing more privileged of it than a regular file an unprivileged
  qemu process can open and map. Both guests attach the same backing
  file, so the same bytes of PCI BAR space are visible to both.
- **One vsock device per guest**, exposing `AF_VSOCK` so a guest can open
  a socket toward the host without any virtual network interface,
  bridge, or IP address in between.
- **One unprivileged `virtiofsd` per guest**, each sharing a host tmpfs
  directory into its guest as a virtio-fs mount.

Every one of these is a per-guest qemu command-line device, not a host
kernel change: the host supplies a shared-memory file, a vsock transport
already built into the kernel it already runs, and a userspace
`virtiofsd` process per guest. None of it asks the host to isolate a
core, raise a priority, or load a module it does not already carry.

## The three transports, and how each one is measured

Every number in this appendix is a round trip, timed on the client's own
`steady_clock` so no cross-machine clock skew can enter it. The one-way
figure reported beside each round trip is that round trip divided by
two, labelled as derived: nothing here ever measures one-way latency
directly, because the two guests have no shared clock to measure it
against.

**ivshmem-plain, the headline lane.** Both guests `mmap` the same PCI
BAR, found by walking `/sys/bus/pci/devices` for a device reporting
vendor `0x1af4` and device `0x1110`, then opening its `resource2` file.
A lock-free single-producer single-consumer ring, the same design
"Wait-free synchronization" measured inside one process, lives in the
mapped region instead of inside one address space: one guest's request
ring, one guest's response ring, each slot written with a release store
and read with an acquire load. No kernel call sits in the data path once
the region is mapped, and no host process reads or forwards a single
byte of it. The client spins on `try_push` and `try_pop` rather than
waiting on an interrupt, the same reason a hot path inside one process
prefers a wait-free ring to a condition variable: a spin that finds data
immediately costs less than the wakeup latency of anything that has to
block and be signaled.

**ivshmem-doorbell, named but not measured.** The same shared region can
add MSI-X interrupts through an `ivshmem-server` process, so a write on
one side raises a doorbell that wakes the other side instead of leaving
it to poll. That trade runs backward for a latency-sensitive core: an
interrupt still has to be delivered, routed to a core, and scheduled in,
and all three steps add exactly the jitter "Taming the host" measured a
hot path losing to timer ticks, context switches, and IRQs. A core that
is already spinning to stay quiet does not want to be interrupted to be
told something is ready; it wants to see the ready flag the instant it
appears. Polling costs CPU time the doorbell would have saved; this
appendix chooses to spend that CPU time and does not measure the
doorbell variant.

**virtio-vsock.** The client opens an `AF_VSOCK` socket to `VMADDR_CID_ANY`
on the host side, which answers as an echo. Guest-to-guest `AF_VSOCK` is
not a native path (the protocol routes through the host, not directly
between two guests), so this lane measures guest-to-host, not
guest-to-guest; everything it costs is the ordinary socket copy and
syscall path, `connect`, `send`, `recv`, the same kernel work any TCP
socket pays, minus the network stack underneath it.

**virtio-fs.** A host tmpfs directory is shared into both guests through
`virtiofsd`, mounted with `cache=never` so a write one guest makes is
visible to the other immediately, instead of waiting out an attribute
cache timeout the way a `cache=auto` mount would. The client writes a
request file; the echo side polls the directory, reads it, and writes a
response file; the client polls for that response. Each ping-pong is
several distinct filesystem operations, a write, a directory poll, a
read, a write back, a poll, a read, and every one of them is its own
round trip through `virtiofsd` on the host, not one local system call.

## Measure

These numbers come from two 2-vCPU KVM guests, so they are VM-shaped,
not comparable to bare metal, and they move from run to run with
whatever the host scheduler happens to be doing to those vCPU threads at
the time. What is stable across runs is the ladder's order and the size
of the gaps between its rungs, not the exact microsecond figures below.
All values are microseconds; sample counts match each lane's own run
(virtio-fs took fewer samples because a round trip there runs in
milliseconds, not microseconds, so a smaller sample is still
representative).

| Lane | Samples | RTT p50 | RTT p99 | RTT p99.9 | One-way p50 (derived) | protocol_errors |
|---|---|---|---|---|---|---|
| ivshmem | 20000 | 0.569 | 0.672 | 37.99 | 0.284 | 0 |
| vsock | 20000 | 163.1 | 5556 | 9318 | 81.6 | 0 |
| virtio-fs | 2000 | 3380 (3.4 ms) | 21924 | 39411 | 1690 | 0 |

The gaps are the finding. At the median, vsock runs about 287 times
slower than ivshmem; virtio-fs runs about 5900 times slower than
ivshmem and about 21 times slower than vsock. Three orders of magnitude
separate the fastest rung from the slowest, inside one host, for the
same 64-byte record. ivshmem's own p99.9 jumps to 37.99 microseconds
from a p50 under a microsecond, a guest-scheduling stall on an otherwise
flat distribution; a shared-memory ring removes the kernel and the host
process from the data path, but it cannot remove the two vCPU threads
underneath it from the host's own scheduler, the same ceiling "Taming
the host" named for a single guest's own hot path. vsock's tail stretches
further still, p99 at 5556 against a p50 of 163, because every round
trip pays a socket copy and a syscall, and any one of twenty thousand
can land behind other guest or host scheduling work. virtio-fs holds the
widest spread of the three: a p50 already in milliseconds, before any
tail is even considered, because every ping-pong is several `virtiofsd`
round trips stacked in sequence, not one shared write.

## Trade-offs

Reach for ivshmem when both ends of the handoff are under your control
and the deadline is tight enough that a hundred-plus-microsecond socket
round trip would already blow it. The cost is real: a lock-free ring
across a shared PCI region is more to build and to get right than
opening a socket, and polling spends a core's own cycles rather than
sleeping between messages, the same spend-CPU-to-save-latency trade
"Wait-free synchronization" made inside one process. Doorbell-interrupt
ivshmem trades some of that CPU spend back for added jitter, which is
why this appendix names it rather than measures it: it is the wrong
reach for the same workload this lab is built around, and a better reach
only for one where the two guests mostly sit idle and a wakeup once in a
while beats a core that never stops spinning.

Reach for vsock when a zero-config socket is worth the kernel's own copy
and syscall cost, which is most everything that is not itself on the
sortation line's scan-to-divert path: control-plane traffic, health
checks, a management connection between two guests that only need to
talk occasionally and do not want to provision a shared memory region or
a shared directory to do it.

Reach for virtio-fs when the data already is a file and the two
guests already read and write it as one, a shared configuration
directory, a log drop point, an image or model artifact one guest
produces and the other consumes. It is the wrong tool for a hot-path
handoff, visible directly in the milliseconds this appendix measured
for a 64-byte record that would cross in well under a microsecond over
shared memory.

Past all three of these sits a heavier path this appendix does not
measure: DPDK's vhost-user transport over shared HugePages, which moves
a user-space packet ring between a guest and a host-side poll-mode
driver at line rate, bypassing the guest kernel's own network stack
entirely. It is the next step past ivshmem for a workload that needs to
move packets, not records, at the highest rate a NIC can sustain; this
lab's unprivileged, no-HugePages constraint keeps it out of scope here,
named as where this goes next rather than measured alongside the three
transports above.

## Build, run, observe

```bash
cd examples/12-inter-vm-ipc && ./demo.sh build && ./demo.sh provision && ./demo.sh run
```

`run` ships the benchmark binary to both guests, runs all three lanes in
sequence, and writes one profile-labelled file per lane into
`results/{ivshmem,vsock,virtiofs}.txt`. Read each file for its
`rtt_p50_us` figure first and line the three up against the ladder
above; then check `protocol_errors=0` on every lane, the count of
echoed records that came back with the wrong sequence number, which
should read zero on every run this lab produces. A nonzero count there
means a lane answered out of order or dropped a record, not merely that
it answered late, and is worth more attention than any one quantile.

## What you learned

- Two guests on one host can hand a record to each other through a
  shared PCI memory region, a socket, or a shared filesystem, and the
  three do not cost the same by a wide margin.
- An unprivileged lab can still back a shared-memory device with a
  `/dev/shm` file instead of host HugePages, with no host kernel change
  and no `sudo` on the host.
- A round trip measured on the client's own clock avoids cross-machine
  clock skew; a one-way figure derived from it as half the round trip
  is a convenience, not a second measurement.
- A latency-sensitive core polls a shared ring instead of taking a
  doorbell interrupt, because the interrupt's own delivery and
  scheduling cost is exactly the jitter a quiet core is built to avoid.
- Measured here, ivshmem, vsock, and virtio-fs span three orders of
  magnitude at the median, from under a microsecond to several
  milliseconds, for the same 64-byte record on the same pair of guests.

## For deeper coverage

- "ivshmem-spec" (QEMU project, `docs/specs/ivshmem-spec.txt`): the
  device specification this appendix's ivshmem-plain lane implements
  against; see `bibliography.md`.
- "virtio-fs" (virtio-fs project, virtio-fs.gitlab.io): the project
  documentation for the shared-filesystem transport this appendix's
  virtio-fs lane measures.
- `vsock(7)` (Linux kernel documentation): the `AF_VSOCK` address family
  this appendix's vsock lane connects over, and why guest-to-guest is
  not a native path within it.
