# r06 plan — Chapter 10 "Taming the host" (the single VM-lab chapter)

Approved by the owner 2026-11-27 ("Approve as planned"). Captured here as the
relay checkpoint so a dropped session can resume.

## Approach

One C++23 example, `examples/10-taming-the-host/cpp/`: a jitter harness that runs
the scan-to-divert hot path (reusing the frozen `line_simulator` +
`measure::LatencyRecorder`) in a tight measured loop against a controllable
background noise load, with the taming techniques applied as runtime-selectable
**lanes**: `untuned`, `pin` (CPU affinity), `rt` (SCHED_FIFO), `mlock` (mlockall
+ prefault), `all-tamed` (pin + rt + mlock on an isolated CPU). CPU isolation
(`isolcpus`/`nohz_full`) is a guest boot param, not a runtime lane; the
`all-tamed` lane pins onto the isolated core. `cyclictest` is the independent
jitter probe, run by `demo.sh` inside the guest before and after tuning. Headline
effect at p99.9. No Rust in this chapter.

Build the release binary (static libc++/libc++abi) on the host, ship it into one
throwaway guest `lowlat-target` over the lab vsock ssh, run harness + cyclictest
there, pull results back, scrub them. Guest lifecycle via a repo copy of
`scripts/lab/` keyed to `LAB_PREFIX=lowlat`, all through `qemu:///system` socket
activation. No host sudo, no host mutation. Existing `crc` guest untouched.

## Honesty framing for in-guest cyclictest (owner-approved)

A guest cannot isolate its vCPU threads from the host scheduler, so even the
"after" tail is host-bounded. Present cyclictest before/after as an internal
within-VM comparison showing method + direction, with this caveat verbatim in the
prose and every results header: "These numbers are VM-shaped. They show the
method and the direction of each taming technique as a before/after inside one
KVM guest; the magnitudes are not comparable to bare metal or to a tuned host,
because the guest cannot isolate its vCPU threads from the host scheduler." Every
number stays VM-profile-labelled. If a technique shows no within-VM effect, say
so and keep the number. `virsh vcpupin` allowed ONLY as a labelled fallback if
the within-VM signal is weak (libvirt-level knob, not a host kernel/sysctl
change); never silent.

## Steps

### (a) Host-side — run normally
1. Scaffold the C++ example under `examples/10-taming-the-host/cpp/`
   (`hot_path`, `noise_load`, `tuning` wrappers that degrade gracefully when
   unprivileged, `jitter_trial`, `main`, tests). Static-link option for the
   shipped artifact.
2. Wire into `examples/CMakeLists.txt`; build clean in default/asan-ubsan/tsan/
   release.
3. Figure 10.1 (paired SVG + .excalidraw) via `lgtm-diagram-generator`.
4. `examples/10-taming-the-host/demo.sh` — host build + guest-drive orchestrator
   over `scripts/lab/` (build/provision/snapshot/before/tune/after/down).
5. Copy + adapt `scripts/lab/` (LAB_PREFIX=lowlat, FEDORA_VER=45, trimmed
   cloud-init: realtime kernel + `realtime-tests` for cyclictest + libstdc++;
   behavioral readiness probe `command -v cyclictest`); add `scripts/lab/tune-vm.sh`
   (install RT kernel, set default by BLS id via `grub2-set-default`, append
   isolcpus/nohz_full/rcu_nocbs, reboot, verify).
6. Make `scripts/profile.sh` guest-aware (virt=kvm-guest, isolation from
   /proc/cmdline, RT-vs-non-RT kernel, generic CPU class only). `_lib` stays frozen.
7. `_docs/10-taming-the-host.md` house spine; add Figure 10.1 to `diagrams.html`,
   Ch10 row to `_example_pages/index.md`. Numbers filled after the guest run.
8. Ch10 block in `_plans/dependency-pins.md`.

### (b) Serial guest block — one `lowlat-target`, strictly one at a time
9. Provision lowlat-target; confirm readiness (cyclictest present).
10. Snapshot `lab-ready`.
11. BEFORE run (stock kernel): untuned lane + cyclictest; pull + scrub.
12. Tune: install RT kernel, set default by BLS id, append isolation cmdline, reboot, verify.
13. Snapshot `lab-ready-rt`.
14. AFTER run (RT + isolated): all-tamed + pin/rt/mlock lanes + cyclictest on isolated CPU; pull + scrub.
15. validate.py; fill every figure in the chapter from results; lab-down.

### Release (push gated on explicit owner approval)
16. `lgtm-github` flow: branch release/r06 -> PR -> squash-merge -> tag r06.x ->
    notes-only release -> verify Pages. Update iteration-plan.md r06 row + bank.

## Carried-nit fold-in
- Part-ordering 5/6/9-vs-7/8: set Ch10 cleanly (order 10); do NOT reopen shipped
  Ch9; leave the deeper reading-order-vs-number decision to r07.
- Percentile per-call sort: stays deferred (`_lib` frozen this iteration).
- CLAUDE.md voice-scanner false positive: close if the scanner config is in-repo;
  else record still-open.
- Word counts: hold Ch10 ~2000; run voice + idiomatic passes before release.

## RT-kernel decision (recorded 2026-11-27, within approved fallback)

Verified during Phase 2: Fedora 45 ships no `kernel-rt` in base/updates; the
stock kernel is `CONFIG_PREEMPT_DYNAMIC` (tunable to `preempt=full`). A full
PREEMPT_RT kernel exists only via the `@kernel-vanilla/stable` COPR, whose
Fedora-45 chroot was empty at check time. The outline's Ch10 scope (isolcpus/
nohz_full, pinning, RT scheduling = SCHED_FIFO, mlock, cyclictest before/after)
is fully satisfiable on the stock kernel, since SCHED_FIFO needs no PREEMPT_RT
kernel. Guest block therefore measures the real before/after with isolcpus/
nohz_full + preempt=full + pin + SCHED_FIFO + mlock as the spine, and ATTEMPTS
the PREEMPT_RT COPR kernel opportunistically: if the chroot is populated at run
time, add it as a labelled bonus lane; if not, the prose states which kernel was
used and names PREEMPT_RT as the further step. No faked RT boot. This is the
plan's own risk-1 fallback, pre-cleared by the owner's "Approve as planned".

## Risks
- RT kernel won't boot in nested KVM -> verify uname -rv + CONFIG_PREEMPT_RT=y +
  /proc/cmdline; revert + reword if it fails.
- cyclictest flat/inverted in VM -> framing absorbs it; keep the number, lean
  headline on harness lanes; vcpupin fallback (labelled).
- grubby/BLS btrfs gotcha -> grub2-set-default <BLS id>, post-reboot uname assert.
- Fedora Cloud image 404 -> verify BASE_IMG before first download.
- glibc forward-incompat -> pin guest Fedora 45 + static-link; detected at first run.
- host-passthrough CPU leak -> profile.sh generic class + scrub every pulled file +
  validate.py host-ids gate.
- Wrong cyclictest package -> behavioral readiness probe fails loud.
- Wall-clock: provision + RT install + two reboots, serial; snapshots make
  re-runs cheap.

## Verification status (banked here, not on the reader page)

r06 SHIPPED-PENDING-PUSH 2026-11-28. Ch10 "Taming the host" measured on the
direct-qemu lab (2-vCPU Fedora 44 guest, stock kernel 6.19.10 +
isolcpus=1/nohz_full=1/rcu_nocbs=1/preempt=full):

- C++ example builds clean on the host in all four CMake lanes (default,
  asan-ubsan, tsan, release). ctest: 20/20 ch10 cases on default + asan-ubsan +
  tsan (tsan clean, no race reports); 1 environment-gated skip
  (MemoryLockingDegradesGracefullyWhenDenied). Static libc++ release binary runs
  on the guest's older glibc.
- Harness (burst of 1000 scan-to-divert passes, 20000 samples, 2 noise workers):
  untuned p50 5399us / p99.9 11905us; tamed lanes p50 ~1390us (~3.9x); rt lane
  tightest tail p99.9 1880us (~6.3x). cyclictest before p99 866us/max 5481us;
  after p99 487us/max 4630us; deep tail (p99.9 ~2797us) host-bound = VM ceiling,
  labelled non-comparable to bare metal.
- Every chapter number maps to a results file (Opus validator claims-audit GO,
  2026-11-28). validate.py all PASS (distribution, harness-cap, host-ids);
  10.0.2.0/24 SLIRP exemption is gate-only, still fails on real LAN/routable IPs.
  Voice 0 ban-tier. examples/_lib + common unchanged. Site wiring complete
  (Figure 10.1, examples index, dependency-pins). No reader-facing verification
  footer in the chapter (owner directive); example README carries none either.
