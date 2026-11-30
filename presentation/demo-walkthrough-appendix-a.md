# Demo walkthrough: speaker runbook (Appendix A, inter-VM IPC)

The runbook for presenting the Appendix A demo live, alongside
`latency-patterns-appendix-a-inter-vm-ipc.pptx`. It maps each slide to a
command, gives the output to expect, and carries a fallback for a cut demo
slot. The reader-facing version of the same walkthrough, with full expected
output, is the "Exercise it yourself" section of Appendix A on the site.

## Pre-flight (do this before the session)

The two guests take a few minutes to boot and the first build takes longer,
so do not run them cold in front of an audience. Before the talk:

```bash
cd examples/12-inter-vm-ipc
./demo.sh build          # host: static-libc++ ipc_bench
./demo.sh provision      # boot guests A and B, wait for SSH
./demo.sh run            # confirm all three lanes write results/ and protocol_errors=0
```

Leave the pair provisioned. During the session you re-run only `./demo.sh run`,
which takes seconds, and show the results files you already have. Run
`./demo.sh down` after the talk.

Check the three device nodes the lab needs are usable by your user, on the
machine you will actually present from:

```bash
ls -l /dev/kvm /dev/vhost-vsock && ls -ld /dev/shm
```

## The arc, mapped to the deck

| Slides | Beat | Live action |
|---|---|---|
| 1-2 | One deadline, two guests | none (set up the problem) |
| 3-4 | Three paths; the shared-memory ring | none (architecture) |
| 5-6 | The ladder; read the distribution | `./demo.sh run`, then `cat results/ivshmem.txt` |
| 7 | Match the transport to the job | none (the trade-off) |
| 8 | Run it yourself | show the four subcommands |
| 9-10 | Where it goes next; references | none (close) |

## Step 1: Build (pre-flight, slide 8)

`./demo.sh build` compiles the benchmark with a static C++ standard library
so it runs on the guest's older glibc. It prints the binary path and its
`ldd`, which lists only the C library, the math library, and the loader. If
you demo this live, do it before the audience arrives; the build is not a
spectator event.

## Step 2: Provision (pre-flight, slides 1-4)

`./demo.sh provision` boots both guests from one qemu invocation with the
shared-memory device, a vsock device each, and a `virtiofsd` each, then waits
for SSH. Do this in pre-flight. While it is the architecture slides' turn
(3-4), the pair is already up.

## Step 3: Run the lanes (slide 5)

This is the one command to run live. It finishes in seconds against the
already-booted pair:

```bash
./demo.sh run
```

Point at the three `rtt_p50_us` lines as they print: about 0.57, then about
163, then about 3,380 microseconds. Say out loud that the exact numbers will
differ from the slide and from the last run, because two 2-vCPU guests share
the host scheduler, and that the gaps are the finding.

## Step 4: Read a distribution (slide 6)

```bash
cat results/ivshmem.txt
```

Scroll to the histogram. Nearly every round trip is in the first bucket;
p99.9 sits far out at about 38 microseconds. Make the point that an average
would land in a gap where almost nothing falls, and would hide that tail
completely. Confirm `protocol_errors=0` on screen.

## Step 5: The close (slides 7-10, no command)

Slide 7 is the decision: shared memory for a hot path you own, vsock for a
zero-config control link, virtio-fs for data that already is a shared file.
Slide 9 names DPDK vhost-user as the next step past shared memory, and points
at Appendix B (RDMA across hosts) and Appendix C (the same on OpenShift
Virtualization).

## Troubleshooting

- **A lane shows `protocol_errors` greater than zero.** A record came back
  out of order or was dropped. Re-run `./demo.sh run`; if it persists, the
  pair is in a bad state, so `./demo.sh down` and `./demo.sh provision` again.
- **`provision` hangs waiting for SSH.** The guests did not boot. Check
  `/dev/kvm` is usable by your user. `./demo.sh down` and retry.
- **The ivshmem lane fails to map the device.** The in-guest run needs the
  guest's own `sudo` (the BAR is root-only inside the guest); the demo script
  already runs each lane under it, so a bare re-run is the fix.
- **virtio-fs numbers look like a flat timeout.** The mount must be
  `cache=never`; the provision scripts set it, so re-provision if a lane was
  edited by hand.

## One-paragraph version (if the demo slot is cut)

Two VMs on one host can hand a 64-byte parcel record back and forth three
ways. Shared memory with a lock-free ring does it in about half a
microsecond with no kernel in the path. A vsock socket does it in about 163
microseconds, paying the kernel's copy and syscall. A shared virtio-fs file
does it in about 3,380 microseconds, because every ping-pong is several
`virtiofsd` round trips. Three orders of magnitude, inside one host, for the
same record. Measure the distribution rather than the average, because the missed
deadline lives in the tail. The whole thing runs unprivileged on a plain
workstation with no change to the host.
