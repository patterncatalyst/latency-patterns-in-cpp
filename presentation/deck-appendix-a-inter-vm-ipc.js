// deck-appendix-a-inter-vm-ipc.js - "Latency: A Practical Guide in C++"
// Companion demo deck for Appendix A: sharing memory between virtual machines.
// Diagram-led, a few slides, built to run alongside the examples/12 demo.
// Red Hat-branded 16:9. Build:  node deck-appendix-a-inter-vm-ipc.js  (from presentation/)

"use strict";

const H = require("./deck-helpers.js");
const {
  COLOR, FONT, W, ASSETS, PNG,
  newDeck, addFooter, addContentTitle, addBullets,
  addStatusTable, addDiagramSlide, addCodeSlide, addCaption, addNotes,
} = H;

const OUT = "latency-patterns-appendix-a-inter-vm-ipc.pptx";

const pres = newDeck();
pres.title = "Latency: A Practical Guide in C++ - Appendix A: Sharing Memory Between Virtual Machines";
pres.author = "Pattern Catalyst";
pres.company = "Pattern Catalyst";
let pageNum = 0;

function S() {
  const s = pres.addSlide(); pageNum += 1; addFooter(s, pageNum); return s;
}
function diagram(eyebrow, title, png, caption, notes, opts) {
  const s = S();
  addDiagramSlide(s, eyebrow, title, png, caption, opts || {});
  addNotes(s, notes);
  return s;
}

// ===========================================================================
// Slide 1: Cover
// ===========================================================================
{
  const s = pres.addSlide();
  pageNum += 1;
  s.background = { color: COLOR.white };
  try { s.addImage({ path: `${ASSETS}/cover-panel.png`, x: 0, y: 0, w: W, h: 7.5 }); } catch (e) {}
  s.addText("LATENCY: A PRACTICAL GUIDE IN C++", {
    x: 6.00, y: 1.98, w: 6.90, h: 0.34,
    fontFace: FONT.title, fontSize: 14, bold: true, color: COLOR.red, charSpacing: 6,
    align: "left", valign: "middle",
  });
  s.addText([
    { text: "Sharing Memory", options: { breakLine: true } },
    { text: "Between Virtual Machines" },
  ], {
    x: 5.95, y: 2.42, w: 6.95, h: 2.00,
    fontFace: FONT.title, fontSize: 40, bold: true, color: COLOR.ink,
    align: "left", valign: "top",
  });
  s.addText("Appendix A, a guided demo - one parcel handoff, three transports, three orders of magnitude", {
    x: 6.00, y: 4.55, w: 6.70, h: 0.90,
    fontFace: FONT.body, fontSize: 17, italic: true, color: COLOR.caption,
    align: "left", valign: "top",
  });
  try { s.addImage({ path: `${ASSETS}/logo-candidate-2.png`, x: 11.10, y: 6.80, w: 1.55, h: 0.37 }); } catch (e) {}
  addNotes(s, "This is the companion demo deck for Appendix A of Latency: A Practical Guide in C++. Every earlier chapter measured scan-to-divert inside one box. This appendix measures what it costs when the scanner and the service that decides a parcel's chute run as two separate virtual machines on one host, and it answers that question three ways: a shared memory region, a socket, and a shared filesystem. The whole thing runs on a plain workstation with no change to the host, no libvirt, and no root on the host itself. By the end you can stand the lab up yourself and read the same ladder off your own guests. The numbers on these slides come from a real run against the book's example code on two 2-vCPU KVM guests; they are VM-shaped and not comparable to bare metal, and the point is the gaps between the rungs, which hold steady, rather than the exact microseconds, which do not.");
}

// ===========================================================================
// Slide 2: The situation
// ===========================================================================
diagram(
  "THE SITUATION",
  "The deadline does not stop at the VM boundary",
  "scan-to-divert-line",
  "Figure: the parcel sortation line. The scan and the decide step still share one physical deadline, even when they run as two guests.",
  "A sortation line senses a parcel, decides its chute, and acts on that decision before the parcel reaches the diverter. That budget is physical: belt speed times the distance from the scanner to the diverter is the deadline, and it does not care how the software is deployed. In practice the scanner that reads the barcode and the service that decides the chute often run as separate guests on one host, split apart for isolation, for patching on different schedules, or because one came from a vendor image nobody wants to touch. The decision still has to come back before the parcel arrives. Crossing a VM boundary to make that round trip is not free, and the three ways to cross it do not cost the same. That gap is what this appendix measures."
);

// ===========================================================================
// Slide 3: Three paths (Figure A.1)
// ===========================================================================
diagram(
  "THREE TRANSPORTS",
  "Three ways the same two guests can hand off a record",
  "inter-vm-ipc-paths",
  "Figure A.1: shared memory with no kernel in the path, a vsock socket through the kernel, and a shared virtio-fs directory through two virtiofsd round trips.",
  "The same two guests have three ways to pass one parcel record back and forth. First, a shared memory region: both guests map one PCI BAR, backed by a file in /dev/shm, with a lock-free ring living inside it. No kernel call sits in the data path once the region is mapped, and no host process reads a byte of it. Second, a vsock socket: the guest opens an AF_VSOCK socket to a host echo and back, which pays the ordinary socket copy and syscall cost, without a network stack underneath. Guest-to-guest vsock is not a native path, so this lane measures guest-to-host. Third, a shared virtio-fs directory: one guest writes a request file, the other polls and answers, and every ping-pong is several filesystem operations, each its own round trip through virtiofsd on the host. Shortest path to longest, top to bottom. None of the three asks the host to isolate a core, raise a priority, or load a module it does not already carry."
);

// ===========================================================================
// Slide 4: ivshmem ring
// ===========================================================================
diagram(
  "THE HEADLINE LANE",
  "ivshmem: a wait-free ring in shared PCI memory",
  "wait-free-spsc-handoff",
  "Figure: the single-producer single-consumer ring. The same wait-free design used inside one process, now living in memory both guests map.",
  "The fast lane reuses a structure from earlier in the guide: a single-producer single-consumer wait-free ring, the kind the wait-free synchronization chapter measured inside one process. Here the ring lives in the shared PCI region instead of inside one address space. One guest owns the request ring, the other owns the response ring, each slot written with a release store and read with an acquire load. The client spins on try-push and try-pop rather than waiting on an interrupt, for the same reason a hot path inside one process prefers a wait-free ring to a condition variable: a spin that finds its data immediately costs less than the wakeup latency of anything that has to block and be signaled. The same shared region could raise a doorbell interrupt instead of being polled, but an interrupt has to be delivered, routed to a core, and scheduled in, and all three steps add exactly the jitter a quiet core is built to avoid. So the lab spends the CPU to poll, and does not measure the doorbell variant."
);

// ===========================================================================
// Slide 5: The ladder (headline result)
// ===========================================================================
diagram(
  "THE RESULT",
  "One record, three transports, three orders of magnitude",
  "inter-vm-ipc-ladder",
  "Figure: round-trip p50 for one 64-byte record. ivshmem under a microsecond, vsock in the hundreds, virtio-fs in the milliseconds.",
  "This is the finding. For the same 64-byte parcel record on the same pair of guests, shared memory completes the round trip in about half a microsecond, the vsock socket takes about 163 microseconds, and the shared file takes about 3,380 microseconds, which is 3.4 milliseconds. At the median, vsock runs roughly 287 times slower than shared memory; virtio-fs runs about 21 times slower again, and nearly 6,000 times slower than shared memory. Three orders of magnitude separate the fastest rung from the slowest, inside one host, for one small record. The scale here is logarithmic, so each bar is already compressing a large multiple into a short step. These are two 2-vCPU guests sharing the host scheduler, so the exact microseconds move from run to run. What stays constant is the order of the rungs and the size of the gaps between them, and that is what you design against.",
  { w: 11.6, h: 4.3, x: 0.85 }
);

// ===========================================================================
// Slide 6: Read the distribution
// ===========================================================================
diagram(
  "HOW TO READ IT",
  "A distribution, never a mean",
  "mean-versus-tail",
  "Figure: the average sits where almost nothing lands. The tail is where a missed deadline lives.",
  "Each lane is reported as a distribution, not an average, and the reason is the same one that runs through the whole guide. On the shared memory lane, nearly every one of twenty thousand round trips lands under a microsecond, while p99.9 jumps to about 38 microseconds. That tail is not the ring; the ring removed the kernel and the host process from the data path. It is the two vCPU threads underneath the ring, which the host scheduler can still stall, the same ceiling the taming-the-host chapter named for a single guest. An average over those twenty thousand samples would sit in a gap where almost no round trip lands, and it would hide the stall completely. A sortation line misses its deadline in the tail, so the tail is the number that decides whether the design holds, and the full distribution is the only way to see it. Read protocol-errors as zero on every lane before trusting any quantile: a nonzero count there means a lane answered out of order or dropped a record, which matters more than answering late."
);

// ===========================================================================
// Slide 7: When to reach for which
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "THE TRADE-OFF", "Match the transport to the job");
  addStatusTable(s, [
    { code: "ivshmem", name: "shared memory", purpose: "Both ends are yours and the deadline is tight. A lock-free ring in shared PCI memory, no kernel in the path. The cost is real: more to build than a socket, and a core spins instead of sleeping." },
    { code: "virtio-vsock", name: "socket", purpose: "A zero-config socket is worth the kernel's own copy and syscall cost. Control-plane traffic, health checks, a management link two guests use only occasionally." },
    { code: "virtio-fs", name: "shared file", purpose: "The data already is a file both guests read and write: a config directory, a log drop, a model artifact. The wrong tool for a hot-path handoff, visible in the milliseconds it measured." },
  ], { colW: [2.30, 2.10, 7.69], rowH: 1.18, y: 1.95, h: 4.2 });
  addNotes(s, "The ladder is not a ranking where the fastest wins every time; it is a map from a transport to the job it fits. Reach for shared memory when both ends of the handoff are under your control and the deadline is tight enough that a hundred-plus-microsecond socket round trip would already blow it. You pay for that speed: a lock-free ring across shared PCI memory is more to build and to get right than opening a socket, and polling spends a core's own cycles rather than sleeping between messages. Reach for vsock when a zero-config socket is worth the kernel's copy and syscall cost, which covers most things that are not themselves on the scan-to-divert path: control-plane traffic, health checks, an occasional management connection. Reach for virtio-fs when the data already is a file the two guests share, a configuration directory, a log drop point, an artifact one produces and the other consumes. It is the wrong tool for a hot-path handoff, and the milliseconds on the ladder show exactly why.");
}

// ===========================================================================
// Slide 8: Run it yourself
// ===========================================================================
{
  const s = S();
  addCodeSlide(s, "RUN IT YOURSELF", "From a clean checkout to the ladder", "bash", [
    "cd examples/12-inter-vm-ipc",
    "",
    "# 1. build the static-libc++ benchmark on the host",
    "./demo.sh build",
    "",
    "# 2. boot the two-guest pair (ivshmem + vsock + virtio-fs)",
    "./demo.sh provision",
    "",
    "# 3. ship the binary, run all three lanes, write results/",
    "./demo.sh run",
    "",
    "# 4. read a full distribution, check protocol_errors=0",
    "cat results/ivshmem.txt",
    "",
    "# 5. the ring's correctness, no VM needed",
    "ctest --preset default -R ShmRing",
    "",
    "./demo.sh down     # stop the guests, leave the host untouched",
  ], "The full walkthrough, with the output to expect at each step, is in Appendix A.", { fontSize: 12.5 });
  addNotes(s, "The demo is one script with four subcommands, and the appendix walks through each step with the output to expect. Build compiles the benchmark on the host with a static C++ standard library, so it runs on the guest's older glibc, the same recipe the taming-the-host chapter uses. Provision boots the two guests from one qemu invocation, with the shared memory device, a vsock device each, and a virtiofsd each already attached, then waits until both answer over SSH. Run ships the binary to both guests and drives the three lanes in turn, printing the head of each distribution and writing one profile-labelled file per lane into results. Open a results file to see the whole distribution and its histogram, and confirm protocol-errors reads zero. The ring at the heart of the fast lane also has an in-process test that needs no guest at all, so you can check its correctness with a single ctest run. Down stops both guests and removes their disk images and backing files, leaving the host exactly as it was. Nothing in the whole sequence touches the host kernel or uses root on the host."
  );
}

// ===========================================================================
// Slide 9: Where this goes next
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "WHERE THIS GOES NEXT", "Past the three transports");
  addBullets(s, [
    "DPDK vhost-user over shared HugePages: a user-space packet ring between a guest and a host-side poll-mode driver, at line rate, bypassing the guest kernel's network stack.",
    "It is the next step past ivshmem for moving packets rather than records, at the highest rate a NIC can sustain.",
    "This lab's unprivileged, no-HugePages constraint keeps it out of scope here; it is named as the direction, not measured.",
    "The cross-host version of the same idea, remote memory over RDMA, is Appendix B; running that architecture on OpenShift Virtualization is Appendix C.",
  ], { fontSize: 16.5 });
  addNotes(s, "Three transports do not exhaust the space. Past all three sits a heavier path this appendix names but does not measure: DPDK's vhost-user transport over shared HugePages, which moves a user-space packet ring between a guest and a host-side poll-mode driver at line rate, bypassing the guest kernel's own network stack entirely. It is the next step past shared memory for a workload that needs to move packets, not records, at the highest rate a NIC can sustain. This lab holds to an unprivileged, no-HugePages constraint so it never changes the host, and that constraint is exactly what keeps vhost-user out of scope, so it is named as the direction this goes rather than measured alongside the three. The same question asked across two physical hosts, rather than two guests on one, is remote memory over RDMA, which the next appendix takes up, and the appendix after that runs that architecture on OpenShift Virtualization.");
}

// ===========================================================================
// Slide 10: References
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "FOR DEEPER COVERAGE", "References and where to run it");
  addBullets(s, [
    "QEMU project, ivshmem device specification (docs/specs/ivshmem-spec.txt): the device the shared-memory lane implements against.",
    "virtio-fs project (virtio-fs.gitlab.io): the shared-filesystem transport the virtio-fs lane measures.",
    "vsock(7), Linux kernel documentation: the AF_VSOCK address family, and why guest-to-guest is not a native path.",
    "The guide: github.com/patterncatalyst/latency-patterns-in-cpp and patterncatalyst.github.io/latency-patterns-in-cpp",
  ], { fontSize: 16.5 });
  addNotes(s, "Three primary sources sit behind this appendix, and all three are worth keeping open while you run the lab. The QEMU ivshmem device specification is what the shared-memory lane implements against, down to the vendor and device IDs the code walks the PCI tree to find. The virtio-fs project documentation covers the shared-filesystem transport and the cache-never mount option the lab depends on, so a write one guest makes is visible to the other immediately rather than waiting out an attribute cache timeout. The vsock manual page documents the AF_VSOCK address family the socket lane connects over, and is where the guest-to-guest limitation is spelled out. The repository and the published site carry the full example, the demo script, and the measured results, for anyone who wants to produce the ladder on their own two guests rather than read these numbers off a slide.");
}

// ===========================================================================
pres.writeFile({ fileName: OUT })
  .then(p => {
    const slideCount = pageNum;
    let notesCount = 0;
    for (const sl of pres.slides) {
      if (sl._slideObjects && sl._slideObjects.some(o => o._type === "notes")) notesCount += 1;
    }
    console.log("WROTE", p, "slides:", slideCount, "notes:", notesCount);
    if (notesCount !== slideCount) {
      console.error("MISMATCH: slides", slideCount, "notes", notesCount);
      process.exit(1);
    }
  })
  .catch(e => { console.error(e); process.exit(1); });
