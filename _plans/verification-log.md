---
name: r08 verification log
layout: plan
---

# Verification log (banked from reader chapters, r08)

These are the per-chapter `Verification status` footers that shipped on the
reader pages through r07. Reader pages should not carry QA narration (the
audience is engineers reading to learn the technique), so r08 moved each
footer here verbatim. The `plans` collection is `output: false`, so this
file is tracked but never published. Each chapter keeps a `## Build, run,
observe` section that tells the reader how to reproduce the result.

## 00-running-example-and-harness.md

*Verification status: <span class="status status--verified">verified</span>.
Built with the default CMake/Conan lane; `ctest --preset default` passes,
including the new `RecordingProbe` tests. `examples/00-running-example/demo.sh`
was run on an unprivileged, untuned development host and produced
`results/baseline.txt` with a non-empty, non-uniform distribution whose
percentiles sit under the configured deadline, which is the effect this
chapter claims. The percentile and histogram numbers above are copied
directly from that results file. `python3 -I scripts/validate.py` passes
(host-ids, distribution, harness-cap).*

## 01-latency-as-a-distribution.md

*Verification status: <span class="status status--verified">verified</span>.
Built with the default CMake/Conan lane; `ctest --preset default` passes,
including the new `LoadedScanStage` and `distribution_stats` GoogleTests.
The ASan/UBSan lane (`cmake --preset asan-ubsan`) builds clean, its own
`ctest --preset asan-ubsan` passes, and the example binary itself was run
under that lane with no sanitizer report.
`examples/01-latency-as-a-distribution/demo.sh` was run on an unprivileged,
untuned development host and produced
`results/loaded-distribution.txt` with a naive mean far above the naive
median, a naive p99 that misses the stall population outright, and a
corrected p99 that moves into that population, which is the effect this
chapter claims; the naive p99.9, which already caught the stall without
correction, barely moves, and the text above says so rather than
overstating the correction's reach. Every number quoted in this chapter was
copied directly from that results file. `python3 -I scripts/validate.py`
passes (host-ids, distribution, harness-cap).*

## 02-the-latency-budget.md

*Verification status: <span class="status status--verified">verified</span>.
Built with the default CMake/Conan lane; `ctest --preset default` passes,
including the new `PipelineTimingHarness`, stage-workload, and `budget_model`
GoogleTests, with the prior chapters' tests still green. The ASan/UBSan lane (`cmake --preset asan-ubsan`) builds clean,
its own `ctest --preset asan-ubsan` passes, and the example binary runs
clean under that lane with no sanitizer report.
`examples/02-latency-budget/demo.sh` ran on an unprivileged, untuned
development host and produced `results/budget-decomposition.txt` with scan
as the dominant per-stage cost and `scan_to_divert` far under the 750
millisecond deadline, the effect this chapter claims. Every measured number
above was copied directly from that results file; the Little's Law and
Amdahl's Law figures are clearly marked modelling estimates inside `model`
blocks, never reported as measured latencies. `python3 -I
scripts/validate.py` passes (host-ids, distribution, harness-cap).*

## 03-eliminating-work.md

*Verification status: <span class="status status--verified">verified</span>.
Built with the default CMake/Conan lane; `ctest --preset default` passes (56
tests total across every chapter, including this chapter's new
`divert_manifest` and before/after-agreement GoogleTests; every prior
chapter's tests still pass unchanged). The ASan/UBSan lane
(`cmake --preset asan-ubsan`) builds clean, its own
`ctest --preset asan-ubsan` passes, and the example binary runs clean under
that lane with no sanitizer report.
`examples/03-eliminating-work/demo.sh` ran on an unprivileged, untuned
development host and produced `results/eliminating-work.txt` with the
before lane several times slower than the after lane at every percentile
and `chute_mismatches=0`, the effect and the behavioral guarantee this
chapter claims. Every measured number above was copied directly from that
results file. `python3 -I scripts/validate.py` passes (host-ids,
distribution, harness-cap).*

## 04-zero-copy-data-layout.md

*Verification status: <span class="status status--verified">verified</span>.
Built with the default CMake/Conan lane; `ctest --preset default` passes,
including this chapter's new `layout_scan_stage` and `false_sharing`
GoogleTests, with every prior chapter's tests still green. The ASan/UBSan lane (`cmake --preset asan-ubsan`) builds
clean, its own `ctest --preset asan-ubsan` passes, and the example binary
runs clean under that lane with no sanitizer report. Because this
chapter's false-sharing lane is multithreaded, the TSan lane (`cmake
--preset tsan`) was also built and run directly against the example
binary, with no data-race report.
`examples/04-zero-copy-layout/demo.sh` ran on an unprivileged, untuned
development host and produced `results/zero-copy-layout.txt` with the
ledger's before lane consistently slower than the after lane at every
percentile, the unpadded counters consistently slower than the padded
counters, and both `chute_mismatches=0` and the two `*_count_mismatches`
fields at `0`. Every number above was copied directly from that results
file. `python3 -I scripts/validate.py` passes (host-ids, distribution,
harness-cap).*

## 05-wait-free-synchronization.md

*Verification status: <span class="status status--verified">verified</span>.
C++ built with the default CMake/Conan lane; `ctest --preset default`
passes (74 tests total, including this chapter's new `MutexHandoffQueue`,
`SpscRingQueue`, and `HandoffTrial` GoogleTests; every prior chapter's
tests still pass unchanged). The ASan/UBSan lane (`cmake --preset
asan-ubsan`) builds clean and its own `ctest --preset asan-ubsan` passes
(74 tests). Because this chapter is concurrent by definition, the TSan
lane (`cmake --preset tsan`) was built and run both ways required: `ctest
--preset tsan` (74 tests) and the example binary itself run directly under
TSan, with no `ThreadSanitizer` report either time.
`examples/05-wait-free-sync/demo.sh` ran on an unprivileged, untuned
development host and produced `results/wait-free-sync.txt` with the ring
lane faster than the mutex lane at every percentile and every
`dropped_count`/`out_of_order_count`/`duplicate_count` field at `0`; every
number above was copied directly from that file. `python3 -I
scripts/validate.py` passes (host-ids, distribution, harness-cap).

Rust built against the pinned 1.100.0 toolchain. `cargo fmt --check` and
`cargo clippy --all-targets -- -D warnings` on
`examples/05-wait-free-sync/rust/` are both clean. `cargo test` passes 5
unit tests (FIFO order, no loss/duplication, the full-ring boundary, and a
real two-thread concurrent-correctness run) plus the `compile_fail` doc
test on `Sender`, confirmed by relaxing the guard and
watching that same test fail with "compiled successfully, but it's marked
`compile_fail`," then reverting. `cargo build --release` plus
`handoff_bench` produced `results/wait-free-sync-rust.txt` with
`out_of_order_count=0` and `duplicate_count=0`; that number is reported
above as the same technique in Rust, not a comparison against the C++
numbers.*

## 06-exploiting-concurrency.md

*Verification status: <span class="status status--verified">verified</span>.
C++ built with the default CMake/Conan lane; `ctest --preset default`
passes (86 tests total, including this chapter's new `Parcel`,
`ThreadPool`, and `FanoutTrial` GoogleTests; every prior chapter's tests
still pass unchanged). The ASan/UBSan lane (`cmake --preset asan-ubsan`)
builds clean, its own `ctest --preset asan-ubsan` passes (86 tests), and
the example binary runs clean under that lane. Because this chapter is
concurrent by definition, the TSan lane (`cmake --preset tsan`) was built
and both `ctest --preset tsan` (86 tests) and the example binary itself
were run directly under it, with no `ThreadSanitizer` report either time.
`examples/06-exploiting-concurrency/demo.sh` ran on an unprivileged,
untuned development host and produced `results/exploiting-concurrency.txt`
with every `*_mismatch_count` field at `0`; every number above was copied
directly from that file. `python3 -I scripts/validate.py` passes
(host-ids, distribution, harness-cap).

Rust built against the pinned 1.100.0 toolchain. `cargo fmt --check` and
`cargo clippy --all-targets -- -D warnings` on
`examples/06-exploiting-concurrency/rust/` are both clean. `cargo test`
passes 7 unit tests (classify correctness, deterministic generation,
data-parallel agreement with a sequential reference across several worker
counts including more workers than parcels) plus the `compile_fail` doc
test on `run_data_parallel`, confirmed by relaxing the guard and watching
that same test fail with "compiled successfully, but it's marked
`compile_fail`," then reverting. `cargo build --release` plus
`fanout_bench` produced `results/exploiting-concurrency-rust.txt` with
`fanout_rust_data_parallel_mismatch_count=0` and every parcel inside the
fixed deadline; that number is reported above as the same technique in
Rust, not a comparison against the C++ numbers.*

## 07-caching.md

*Verification status: <span class="status status--verified">verified</span>.
C++ built with the default CMake/Conan lane; `ctest --preset default`
passes (119 tests total, including this chapter's 33 new GoogleTests
across `RouteResolver`, `ZipfTrace`, all four eviction policies,
`TtlLruCache`, `Memoizer`, and `classify_dimensions`; every prior
chapter's tests still pass unchanged). The ASan/UBSan lane (`cmake
--preset asan-ubsan`) builds clean, its own `ctest --preset asan-ubsan`
passes (119 tests), and the example binary was run directly under that
lane with no sanitizer report. This chapter's example is single-threaded,
so there is no TSan lane for it (see CLAUDE.md, "Per-chapter deliverables":
TSan applies only to the concurrency chapters).
`examples/07-caching/demo.sh` ran on an unprivileged, untuned development
host and produced `results/caching.txt` with every `mismatch_count` field
at `0`, SIEVE winning hit ratio over the other three policies, and both
TTL lanes showing a nonzero `stale_serve_count` after the simulated
reroute (512 for the short window, 9219 for the long one); every number
above was copied directly from that file. `python3 -I scripts/validate.py`
passes (host-ids, distribution, harness-cap). `examples/_lib` and the
shared line-simulator were not touched; this chapter does not route its
trial through `LineSimulator` (the same choice the two prior chapters made
for a technique better measured as a direct trial than as a full line
run), so nothing about any earlier chapter changed.*

## 08-shard-per-core-partitioning.md

*Verification status: <span class="status status--verified">verified</span>.
C++ built with the default CMake/Conan lane; `ctest --preset default`
passes, including this chapter's 29 new GoogleTests across routing, both
trackers, both trial runners, and skew detection, with every prior
chapter's tests still green. The ASan/UBSan lane builds clean, its own
`ctest --preset asan-ubsan` passes, and the example binary runs clean
under it. Because this chapter is concurrent by definition, the TSan lane
was also built: `ctest --preset tsan` passes, this chapter's test binary
was additionally run 20 times in a direct loop outside ctest, and the
example binary itself ran directly under TSan, with zero
`ThreadSanitizer` reports across all of it.
`examples/08-shard-per-core/demo.sh` ran on an unprivileged, untuned
development host and produced `results/shard-per-core.txt` with
`sharded_vs_shared_lock_state_mismatch_count` at `0`; every number above
was copied directly from that file. `python3 -I scripts/validate.py`
passes (host-ids, distribution, harness-cap). `examples/_lib` and the
shared line-simulator were not touched; like "Exploiting concurrency" and
"Caching," this chapter measures a direct trial rather than a full
`LineSimulator` run, so nothing about any earlier chapter changed.*

## 09-asynchronous-processing.md

*Verification status: <span class="status status--verified">verified</span>.
C++ built with the default CMake/Conan lane; `ctest --preset default`
passes (176 tests total, including this chapter's new GoogleTests across
`BoundedHandoffQueue`, `BufferPool`, `SyncAuditWriter`, `BatchAuditWriter`,
`IoUringBatchAuditWriter`, `EventLoopConsumer`, the hot-path functions, and
the trial runners; every prior chapter's tests still pass unchanged). The
ASan/UBSan lane (`cmake --preset asan-ubsan`) builds clean and its own
`ctest --preset asan-ubsan` passes with no sanitizer report. Because this
chapter is concurrent by definition, the TSan lane (`cmake --preset tsan`)
was built and both `ctest --preset tsan` and the example binary itself
were run directly under it; the multithreaded `EventLoopConsumer` test
suite was additionally looped 20 times under TSan, zero `ThreadSanitizer`
reports across every run. `examples/09-async-processing/demo.sh run` ran
on an unprivileged, untuned development host and produced
`results/async-processing.txt` with `offpath_vs_sync_mismatch_count` and
every `duplicate_count` at `0`, the backpressure demo's `shed_count` and
`missing_from_audit_count` agreeing exactly, and the off-path lane beating
the sync-inline lane's throughput by about 76.0 times; every number above
was copied directly from that file. `python3 -I scripts/validate.py`
passes (host-ids, distribution, harness-cap).

Rust built against the pinned 1.100.0 toolchain. `cargo fmt --check` and
`cargo clippy --all-targets -- -D warnings` on
`examples/09-async-processing/rust/` are both clean. `cargo test` passes 6
unit tests (audit-record round-tripping, deterministic generation,
sync-inline correctness, off-path agreement with sync-inline on the exact
set of records, and backpressure shedding fully accounted for). `cargo
build --release` plus `async_bench` produced
`results/async-processing-rust.txt`, reported above as the same technique
in Rust, not a comparison against the C++ numbers.

The off-path OTLP export was confirmed live against
`examples/09-async-processing/observability/docker-compose.yml` (the house
`lgtm-docker-stack` destination): with the stack up and
`CH09_OTLP_ENDPOINT` set, `ch09_batch_size_ratio` and
`ch09_flush_duration_us_microseconds` both appear in the stack's
Prometheus label set. That stack was brought down again immediately after
and is not required by `demo.sh` or by either results file above.*

## 12-appendix-inter-vm-ipc.md (r10)

*Verification status: verified. `ipc_bench` builds clean in the default,
asan-ubsan, tsan, and release lanes; the `ShmRing` GoogleTest (five cases,
including a 200,000-item two-`jthread` producer/consumer run) passes under
`ctest --preset default`, `--preset tsan`, and `--preset asan-ubsan` with no
sanitizer report. The CH12_STATIC_RELEASE libc++ build links with only
libc/libm/loader dynamic (ch10's recipe) and runs on the Fedora 44 guest.
`scripts/lab/provision-pair.sh` booted two unprivileged direct-qemu guests
sharing one `ivshmem-plain` region on `/dev/shm`, with a vsock device each and
an unprivileged `virtiofsd --cache never` per guest; a feasibility spike first
confirmed guest A's write to the shared BAR2 is read back byte-identical by
guest B. All three lanes were then run via `demo.sh run` on two 2-vCPU KVM
guests and produced `results/{ivshmem,vsock,virtiofs}.txt` with
`protocol_errors=0` on every lane: ivshmem rtt p50 0.569 us, vsock rtt p50
163.1 us, virtio-fs rtt p50 3380 us (VM-shaped, non-comparable to bare metal,
and jittery run to run with host scheduling; the ladder order and the
orders-of-magnitude gaps are the stable result). Every number in the appendix
table is copied from those files. `python3 -I scripts/validate.py` passes
(host-ids, distribution, harness-cap); the lab scripts and demo.sh are
shellcheck-clean; no host kernel, sysctl, boot, package, or service was
changed and no host sudo was used.*

## 13-appendix-rdma.md (r11)

*Verification status: verified (functional, no performance claim). This appendix
reports no measured latency or throughput: the host has no RDMA NIC and no second
physical host, and SR-IOV/PFC/ETS are host and fabric changes the project forbids,
so the hardware figures are described as what the RDMA path delivers in principle,
never measured here. The soft-RoCE demo was run end to end:
`scripts/lab/provision-roce.sh` booted two unprivileged direct-qemu Fedora guests
joined by a private qemu socket NIC; cloud-init installed rdma-core and the rxe
module (kernel-modules-extra pinned to the running kernel); `demo.sh run` brought
up `rxe0` on each guest over a persistent nmcli static IP (a manual `ip addr add`
is wiped by NetworkManager, leaving rxe with no IPv4 GID so rdma_cm cannot bind;
the nmcli connection is the fix), built `rdma_write_demo.c` in-guest, and ran a
one-sided `IBV_WR_RDMA_WRITE` from guest A directly into guest B's registered
buffer. The server reported `RDMA WRITE verified: 4096 bytes matched` with its CPU
uninvolved in the transfer. No latency was timed: rxe runs the verbs in the guest
kernel and its timing is a software artifact, so the demo proves only the verbs
flow, never a representative RDMA number. `python3 -I scripts/validate.py` passes;
the lab scripts and demo.sh are shellcheck-clean; no host kernel, sysctl, package,
or network change and no host sudo were used.*

## 14-appendix-openshift-virt.md (r12)

*Verification status: verified (functional, no performance claim). The runnable
path was run end to end on single-node OpenShift Local: CRC (OpenShift 4.22.14)
with nested virtualization, the OpenShift Virtualization operator (CNV 4.22.16)
installed via Subscription, a HyperConverged resource reaching Available, and two
KubeVirt VMs (roce-a, roce-b) created with bridge binding on the pod network so
each gets a distinct reachable pod IP (masquerade shares one NAT address and
breaks VM-to-VM). Each VM loaded the rxe soft-RoCE driver over its pod-network
interface; rping then transferred data directly between the two VMs over RDMA
(results/kubevirt-roce-run.txt and kubevirt-roce-proof.txt hold the rping payload
echoes). examples/14-openshift-virt-rdma/demo.sh reproduces this (up/vms/run/down),
reading the kubeadmin password from crc at run time and downloading virtctl from
the cluster; it is shellcheck-clean, uses no host sudo, and makes no host kernel
or network change (CRC is a user VM). No latency is reported: rxe runs the verbs
in the guest kernel, so the demo proves only the verbs flow on the platform. The
production SR-IOV passthrough path (SR-IOV Network Operator, NFD, PerformanceProfile,
vfio-pci VF, RoCEv2 PFC/ETS) is described but not run: it needs an RDMA NIC this
host does not have. Single-node OpenShift Local has no live migration or HA
regardless. python3 -I scripts/validate.py passes.*

## 12-appendix-inter-vm-ipc.md guided demo + deck (r13)

*Verification status: verified (documentation + companion deck, no new
measurement). Added an "Exercise it yourself" guided walkthrough to Appendix A:
numbered steps whose commands match examples/12-inter-vm-ipc/demo.sh exactly
(build, provision, run, cat results/ivshmem.txt, ctest -R ShmRing, down) and whose
expected output is copied verbatim from the r10 measured results/ files
(ivshmem/vsock/virtiofs p50 0.569/163.129/3379.659 us), not re-measured. Built the
companion demo deck presentation/deck-appendix-a-inter-vm-ipc.js (10 slides, 10
notes, notesCount==slideCount asserted on build), diagram-led: Figure A.1
(inter-vm-ipc-paths), the SPSC ring (wait-free-spsc-handoff), the mean-versus-tail
figure, and a new latency-ladder figure (assets/diagrams/inter-vm-ipc-ladder.svg +
.excalidraw, bars log-scaled from the same measured p50 values). Deck author/company
set to "Pattern Catalyst" (no owner name in pptx metadata). Added a speaker runbook
presentation/demo-walkthrough-appendix-a.md. QA-rendered slides 5/7/8 (figure
centered, table columns do not wrap, code comments green, logo + page number on
every content slide). lgtm-professional-voice scan reports 0 ban-tier on the new
prose; python3 -I scripts/validate.py passes all three checks.*

## 14-appendix-openshift-virt.md guided demo + deck (r14)

*Verification status: verified (documentation + companion deck, no new
measurement). Added an "Exercise it yourself" guided walkthrough to Appendix C:
numbered steps whose commands match examples/14-openshift-virt-rdma/demo.sh
exactly (up, vms, run, cat results/kubevirt-roce-proof.txt, down stop), plus the
CRC sizing and run-time-only kubeadmin-credential notes. Expected output is copied
from the r12 recorded proof (crc 4.22.14, CNV 4.22.16, VM IPs 10.217.0.94/95, both
rxe0 links ACTIVE, the rping ping-data payloads), not re-run; running CRC live is
~32 GB and multi-minute, and the r12 results are the verified record. Built the
companion demo deck presentation/deck-appendix-c-openshift-virt-rdma.js (10 slides,
10 notes, notesCount==slideCount asserted), diagram-led: one-sided RDMA recap
(rdma-one-sided-write), a new bring-up stack figure
(assets/diagrams/kubevirt-rdma-stack.svg + .excalidraw), Figure C.1
(openshift-virt-rdma), plus bridge-vs-masquerade YAML, the proof, and the SR-IOV
production path as a table. Deck author/company set to "Pattern Catalyst". Added a
speaker runbook presentation/demo-walkthrough-appendix-c.md. QA-rendered slides
5/6/8 (diagram centered, proof backslash escapes render, table columns do not
wrap, logo + page number present). lgtm-professional-voice scan reports 0 ban-tier
on the new prose; python3 -I scripts/validate.py passes all three checks (the CRC
pod IPs are inside the 10.217.0.0/22 range validate.py already exempts).*

## C++ RDMA example for Appendices B and C (r16)

*Verification status: verified (functional, no performance claim). Replaced the C
`rdma_write_demo.c` with an idiomatic C++23 program
(examples/13-rdma-remote-memory/cpp/rdma_write_demo.cpp: RAII wrappers over
libibverbs/librdmacm, exceptions, same one-sided IBV_WR_RDMA_WRITE protocol), with
the pure fill/verify pattern in ch13/rdma_pattern.hpp and a host GoogleTest
(RdmaPattern, 5/5, clang-tidy clean, no VM). Appendix B: built in-guest with g++
and run in the two-guest soft-RoCE lab, "RDMA WRITE verified: 4096 bytes matched"
(results/rdma-write-{client,server}.txt); provision-roce.sh now installs gcc-c++.
Appendix C: the SAME C++ source is delivered into each KubeVirt VM via a cloud-init
Secret (cloudInitNoCloud.secretRef; inline exceeds KubeVirt's 2 KiB limit) and
built in-VM; run end to end on CRC (OpenShift 4.22.14, CNV 4.22.16), two VMs with
distinct pod IPs (10.217.0.59/77), rxe ACTIVE over enp1s0, server reported "RDMA
WRITE verified: 4096 bytes matched" (results/kubevirt-roce-{run,proof}.txt). The
KubeVirt containerDisk was switched to quay.io/containerdisks/fedora:44: the old
fedora-cloud demo disk is EOL Fedora 32 (no rdma_rxe, dead repos); cloud-init now
also installs kernel-modules-extra for rxe. Fixed two latent demo.sh up() bugs
(oc_login ran before crc start; "crc status" exits 0 when Stopped so a stopped
cluster never started). Prerequisites sections added to the examples/12, 13, 14
READMEs and the appendix pages. Appendix B/C pages, the Appendix C deck proof
slide, speaker runbook, and the Examples page updated from rping/C to the C++
program. lgtm-professional-voice: 0 ban-tier on all touched prose. shellcheck
clean. python3 -I scripts/validate.py passes (VM pod IPs are in the exempt
10.217.0.0/22). CRC stopped after the run.*
