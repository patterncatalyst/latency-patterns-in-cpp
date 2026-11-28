# Chapter 10 example: taming the host

This example measures the scan-to-divert hot path against four host-level
taming techniques, applied as runtime-selectable lanes: `pin` (CPU
affinity), `rt` (`SCHED_FIFO`), `mlock` (`mlockall` + prefault), and
`all-tamed` (all three), against an `untuned` baseline. Each sample times
the wall-clock span to clear a burst of a thousand single-parcel passes:
one pass is sub-microsecond, too short for a scheduler tick to land in, so
a burst is the smallest unit the host's jitter actually shows up in.
`ch10::NoiseLoad` runs background worker threads so that jitter is
reproducible. `cyclictest` measures the guest's own scheduling latency
directly, as an independent before/after.

Unlike every other chapter, this one runs its measured binary **inside a
throwaway KVM guest**, never on the development host: `isolcpus`,
`SCHED_FIFO`, `mlock`, and `cyclictest` are privileged, real-time, or
boot-level work, and CLAUDE.md's "Never change the development host" rule
forbids doing any of it to the machine this guide is built on. The binary
is built on the host and shipped into the guest; everything privileged
happens there.

## Layout

```
cpp/
├── include/ch10/
│   ├── hot_path.hpp      # times a burst of scan-to-divert passes (the measured unit)
│   ├── noise_load.hpp    # reproducible background jitter (std::jthread workers, declared last)
│   ├── tuning.hpp        # affinity / SCHED_FIFO / mlockall wrappers; each reports applied-or-not
│   ├── jitter_trial.hpp  # the per-lane runner + result shape
│   └── ...
├── src/      # one .cpp per header, plus main.cpp (CH10_ITERATIONS/CH10_BURST/CH10_NOISE_WORKERS env)
└── tests/    # GoogleTest: tuning status, trial runner, noise-load lifecycle (privilege-free)
results/
├── taming-the-host.txt     # all five harness lanes, one burst distribution each
├── cyclictest-before.txt   # stock-boot scheduling latency (raw histogram)
└── cyclictest-after.txt    # isolated-vCPU scheduling latency (raw histogram)
demo.sh      # host build + serial in-guest lab steps (build/provision/before/tune/after/down)
```

The VM lab itself lives in `scripts/lab/` (direct-qemu: SLIRP user-net +
hostfwd, a dedicated lab ssh key, serial-console log, pidfile + QMP
lifecycle). The binary is built fully against the repo's pinned libc++ so
it runs on the guest's older glibc.

## How to drive it

The guest steps are serial: there is one guest, and a wedged guest takes
the run with it. Run them in order.

```bash
cd examples/10-taming-the-host
./demo.sh build         # host: build the static libc++ release binary
./demo.sh provision     # lab: create the lowlat-target guest (cloud-init installs cyclictest)
./demo.sh before        # guest: cyclictest on the stock boot
./demo.sh tune          # lab: isolcpus/nohz_full/preempt=full on one vCPU, reboot, verify
./demo.sh after         # guest: all harness lanes + cyclictest on the isolated vCPU
./demo.sh down          # lab: shut the guest down (disk preserved)
```

`demo.sh after` runs the binary as `sudo` inside the guest (so
`SCHED_FIFO` and `mlockall` are actually granted), pipes `profile.sh`'s
guest profile into it, and pulls every results file back through
`scripts/scrub-host-ids.py`. No `sudo` and no host mutation ever happen on
the development host; every privileged command runs inside the throwaway
guest. `CH10_ITERATIONS`, `CH10_BURST`, and `CH10_NOISE_WORKERS` override
the run scale.

## Behavioral verification

- On an unprivileged host the tuning wrappers report `applied=0` with a
  reason rather than aborting; inside the guest, run as `sudo`, the lane's
  requested fields read `applied=1`. The results file records both the
  status and the reason, so a technique that did not take is visible, never
  silently skipped.
- `cyclictest` is an independent instrument: its before/after confirms the
  guest's scheduling latency moved in the direction the harness lanes
  claim, without sharing any code with the hot path.
- The GoogleTest suite (run on the host, no privilege needed) checks that
  the tuning wrappers degrade gracefully when denied, that the trial runner
  returns a well-formed distribution, and that `NoiseLoad` starts and stops
  cleanly with no data race (its `std::jthread` members are declared last so
  they join before the state they touch is destroyed).

## What to look for

- The `untuned` burst runs several times slower at the median than any
  tamed lane, because it shares one vCPU with the noise workers; giving the
  burst a core to itself (`pin`) or real-time priority (`rt`) drops the
  median toward the burst's actual compute cost.
- The `rt` lane holds the tightest `p99.9`: preemption, not paging, is what
  this burst loses time to, and `SCHED_FIFO` addresses it directly.
- The numbers are VM-shaped. A guest cannot isolate its own vCPU threads
  from the host scheduler, so the deep tail (and cyclictest's `p99.9`) is
  bounded by the host, not by anything the guest does to itself. The method
  and its direction are real; the magnitudes are not comparable to bare
  metal. See the profile header in each results file.
