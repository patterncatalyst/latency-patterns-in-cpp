// deck-101.js - "Latency: A Practical Guide in C++" - 101: Measuring Latency as a Distribution
// Red Hat-branded 16:9 deck. Build:  node deck-101.js  (from presentation/)

"use strict";

const H = require("./deck-helpers.js");
const {
  COLOR, FONT, W, ASSETS, PNG,
  newDeck, addFooter, addContentTitle, addBullets,
  addStatusTable, addCaption, addSectionDivider, addNotes,
} = H;

const OUT = "latency-patterns-101-measuring-latency.pptx";

const pres = newDeck();
pres.title = "Latency: A Practical Guide in C++ - 101: Measuring Latency as a Distribution";
pres.author = "Pattern Catalyst";
pres.company = "Pattern Catalyst";
let pageNum = 0;

function S() {
  const s = pres.addSlide(); pageNum += 1; addFooter(s, pageNum); return s;
}
function divider(code, title, subtitle, notes) {
  const s = pres.addSlide(); pageNum += 1;
  addSectionDivider(s, code, title, subtitle);
  addNotes(s, notes);
}

// A pattern slide: title + bullets, optional figure on the right.
function patternSlide(eyebrow, title, bullets, fig, caption, notes) {
  const s = S();
  addContentTitle(s, eyebrow, title);
  const hasFig = !!fig;
  addBullets(s, bullets, {
    x: 0.62, y: 1.85, w: hasFig ? 5.55 : 12.09, h: 4.55,
    fontSize: hasFig ? 15.5 : 17,
  });
  if (hasFig) {
    s.addImage({
      path: `${PNG}/${fig}.png`,
      x: 6.45, y: 1.75, w: 6.25, h: 4.35,
      sizing: { type: "contain", w: 6.25, h: 4.35 },
    });
  }
  if (caption) addCaption(s, caption);
  addNotes(s, notes);
  return s;
}

// A reference-table slide (code | name | purpose).
function refTable(eyebrow, title, rows, notes) {
  const s = S();
  addContentTitle(s, eyebrow, title);
  addStatusTable(s, rows, { colW: [3.40, 2.00, 6.69], rowH: 0.78 });
  addNotes(s, notes);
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
    { text: "Measuring Latency", options: { breakLine: true } },
    { text: "as a Distribution" },
  ], {
    x: 5.95, y: 2.42, w: 6.95, h: 2.00,
    fontFace: FONT.title, fontSize: 44, bold: true, color: COLOR.ink,
    align: "left", valign: "top",
  });
  s.addText("101 - Why the average lies, and the pattern catalog that fixes it", {
    x: 6.00, y: 4.65, w: 6.70, h: 0.90,
    fontFace: FONT.body, fontSize: 18, italic: true, color: COLOR.caption,
    align: "left", valign: "top",
  });
  try { s.addImage({ path: `${ASSETS}/logo-candidate-2.png`, x: 11.10, y: 6.80, w: 1.55, h: 0.37 }); } catch (e) {}
  addNotes(s, "Latency: A Practical Guide in C++, the 101 deck. This is the conceptual half of the companion pair. The 201 deck shows each pattern's code and its own measured run; this one makes the case for why measuring latency as a distribution is the whole discipline, and it walks a parcel sortation line through a catalog of ten patterns that each attack a different phase of one fixed timing budget. We start with a number that looks reasonable and is actually hiding the problem, then build the measurement discipline that exposes it, then tour the catalog itself, and close with where Rust shows up and how to read a reading list afterward. Every number on these slides comes from a real run against this book's example code; nothing here is a projection.");
}

// ===========================================================================
// Slide 2: The misleading average
// ===========================================================================
patternSlide(
  "THE PROBLEM WITH AVERAGES",
  "The average is the one number that hides the problem",
  [
    "A naive timing loop over the scan-to-divert line reports a mean of 33.373us, a single number that looks like it describes the system.",
    "The median of the same run is 1.085us: thirty times smaller, because a handful of slow samples drag the mean far from where almost every parcel actually lands.",
    "The mean is not a smaller or rounder version of the real latency. It is a different statistic, and presenting it as the latency is the first mistake this guide corrects.",
  ],
  "mean-versus-tail",
  "The naive mean (33.373us) sits far above where the bulk of samples land; the median (1.085us) is close to the typical case. The mean is the misleading average being debunked here, never a value to report as the real latency.",
  "This is the hook for the whole book. An engineer who reports a mean of 33 microseconds has told a story about a system that does not exist: no parcel actually experiences 33 microseconds, most experience about one, and a few experience far more. Averaging across a skewed distribution produces a number with no physical referent. The fix is not a better average; it is reporting the distribution itself, which is exactly the subject of the next few slides. Keep this number in mind: 33.373us mean versus 1.085us median, same thousand samples, same line. Whenever this deck or the guide shows a mean again, it is because the mean itself is a modelling input, like Little's Law or Amdahl's Law, never a latency being claimed as representative."
);

// ===========================================================================
// Slide 3: A concrete line to measure
// ===========================================================================
patternSlide(
  "THE RUNNING EXAMPLE",
  "A concrete line to measure: parcel sortation",
  [
    "Every pattern in this guide is measured against the same physical line: a parcel enters, gets checkweighed, dimensioned, scanned, labeled, and sorted onto a diverter.",
    "The belt never waits for a slow consumer. A parcel that is not sorted in time rides past its diverter and misses its chute, a real, physical, unrecoverable failure.",
    "That constraint, no backpressure from the belt itself, is what makes latency the metric that matters here, not throughput alone.",
  ],
  "scan-to-divert-line",
  "A parcel moves through checkweigh, dimension, scan, and label stations to a diverter gate; the belt carries it at a fixed speed regardless of whether the sortation decision is ready.",
  "The running example is physical and unforgiving. A web request that is slow can often be retried or queued; a parcel riding past its diverter on a belt moving at two meters per second cannot un-ride past it. That hard physical deadline is what makes this a book about latency distributions rather than throughput averages. The stations shown here, checkweigh, dimension, scan, and label, happen before the decision this guide spends the most time on: scan to divert, the single step that has to finish before the physical diverter gate needs to fire."
);

// ===========================================================================
// Slide 4: The spine metric and its physical budget
// ===========================================================================
patternSlide(
  "THE SPINE METRIC",
  "Scan to divert: sense, decide, act",
  [
    "The spine metric of this whole guide is scan-to-divert latency: the time from the scanner reading a label to the diverter gate receiving its command.",
    "That budget is not a number engineering picked. It is physical: deadline = distance / belt speed. A 1.5-meter run at a 2.0 meter-per-second belt speed gives 750,000us to sense, decide, and act.",
    "Every pattern in the catalog is a way of spending less of that 750,000us budget, or of spending it more predictably.",
  ],
  null,
  null,
  "Scan-to-divert is named explicitly because it is the one interval on the line where sense, decide, and act all have to complete inside a window the physical world sets, not a window a service-level objective sets. The arithmetic is simple and worth saying out loud: a belt moving at 2.0 meters per second covering a 1.5 meter scan-to-diverter run gives exactly 750,000 microseconds, 750 milliseconds, before the gate has to fire. That is an enormous budget in absolute terms, which is part of the point: these patterns are not exotic nanosecond-shaving tricks for a hard real-time control loop. They are ordinary engineering disciplines applied to a budget that is forgiving in absolute terms but completely unforgiving about the tail, because a single parcel riding past its gate is a real failure."
);

// ===========================================================================
// Slide 5: Measure the distribution, not the average
// ===========================================================================
patternSlide(
  "MEASUREMENT DISCIPLINE",
  "Measure the distribution, not the average",
  [
    "A single number cannot describe a latency distribution. Report percentiles, p50, p99, p99.9, alongside a histogram, so a reader sees the shape, not just a summary.",
    "Baseline run on the harness: p50 0.055us, p99 0.076us, p99.9 0.543us, over 1000 samples. The tail is almost ten times the median before the distribution is even stressed.",
    "Every pattern slide later in this catalog reports the same trio, so an improvement is a claim about the shape of the distribution, not a single flattering number.",
  ],
  null,
  null,
  "Percentiles answer a question an average cannot: what does the worst case a customer actually experiences look like. p50 is the typical case; p99 is the case one in a hundred parcels sees; p99.9 is the case one in a thousand sees, and on a line processing tens of thousands of parcels a shift, one in a thousand is not a rare edge case, it is a regular occurrence. The baseline numbers here, p50 0.055 microseconds, p99 0.076, p99.9 0.543, come from the unstressed harness: no load, no contention, just the measurement infrastructure itself. Every pattern from here forward gets judged against before-and-after percentiles in exactly this shape, because a mean improving while the tail gets worse is not an improvement a parcel on the belt would ever notice."
);

// ===========================================================================
// Slide 6: Coordinated omission
// ===========================================================================
patternSlide(
  "MEASUREMENT DISCIPLINE",
  "Coordinated omission: a stall hides missed arrivals",
  [
    "Because the belt never waits, a stall in the measurement loop itself does not pause the parcels arriving behind it; it just stops recording them.",
    "A naive timing loop that measures once per completed operation silently omits every arrival that piled up behind a stall, understating the tail it exists to report.",
    "The correction: naive p99 3.204us looks almost clean; the coordinated-omission-corrected p99 is 7058.704us, because the correction backfills the arrivals the stall hid.",
  ],
  null,
  null,
  "Coordinated omission is the single most consequential measurement bug in latency benchmarking, named by Gil Tene, and it is worth walking through concretely. A one-in-250 parcel in this harness stalls for 8 milliseconds. A naive measurement loop that waits for one operation to finish before timing the next one simply does not observe the parcels that should have arrived during that 8 millisecond stall; it resumes timing as if nothing happened. The naive p99 of 3.204 microseconds is the result: it looks almost fine, because the loop never recorded the cost the stall actually imposed on the parcels queued behind it. The corrected p99, 7058.704 microseconds, backfills those omitted arrivals using the known arrival rate, and it is the number that reflects what a parcel riding the belt during that stall actually experienced. A measurement harness that does not correct for this systematically understates its own tail, often by orders of magnitude."
);

// ===========================================================================
// Slide 7: The budget is physical (Little's Law, Amdahl)
// ===========================================================================
patternSlide(
  "MEASUREMENT DISCIPLINE",
  "The budget is physical: Little's Law and Amdahl",
  [
    "Little's Law relates how many parcels are in flight to arrival rate and time in system: L = lambda x w. At 10 parcels/s arriving and 0.75s in the system, L = 7.5 parcels in flight at any moment.",
    "Amdahl's Law bounds how much parallelism can help: with an estimated 0.82 parallel fraction, the speedup ceiling is about 5.56x, no matter how many cores are thrown at it.",
    "Both are modelling inputs for capacity and design decisions, not measured speedups; they tell you what to expect before you build anything.",
  ],
  "budget-decomposition",
  "Little's Law sizes the in-flight population the line has to hold; Amdahl's Law caps how much of that population a parallel redesign can realistically shrink. Both are planning tools, not benchmark results.",
  "These two laws belong together because they answer two different planning questions before a single pattern is implemented. Little's Law says: given 10 parcels a second arriving and 0.75 seconds average time in the system, the line is carrying 7.5 parcels in flight at any instant, which tells you how much buffer and how much concurrent state the design needs to hold. Amdahl's Law says: if roughly 82 percent of the work is parallelizable, the ceiling on speedup from adding workers is about 5.56x, and the measured progression, 1.70x at two workers, 2.60x at four, 3.54x at eight, shows the curve bending well before it reaches that ceiling. Neither number is a result from running code; both are inputs that tell you what a parallel redesign can plausibly deliver before you spend the engineering effort building one."
);

// ===========================================================================
// Slide 8: Divider - The Catalog
// ===========================================================================
divider("02", "THE CATALOG", "One pattern per budget phase",
  "This divider marks the turn from measurement discipline to the catalog itself. Every pattern that follows targets a specific phase of the scan-to-divert budget: the work itself, how data sits in memory, how threads hand data to each other, how concurrency is exploited, how a slow lookup gets avoided, how state is partitioned across cores, how work gets moved off the timed path entirely, and how the host the code runs on gets tuned so the operating system stops being the largest source of jitter. Nine patterns, one substrate. The 201 companion deck shows each one's code and its own measured run; this deck stays at the level of what each pattern buys and when to reach for it.");

// ===========================================================================
// Slide 9: Eliminate work
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "Eliminate work",
  [
    "The cheapest latency win is work the line never does at all: replace a per-parcel allocation, map lookup, and rebuild with one precomputed array and an O(1) index.",
    "Measured: p50 0.596us to 0.116us (5.1x faster), p99.9 3.619us to 0.254us (14.2x faster). chute_mismatches stayed at 0 across the change.",
    "This pattern comes first in the catalog because it has no downside to weigh: there is no concurrency to reason about and no new failure mode, only work that no longer has to happen on every parcel.",
  ],
  "eliminating-work-before-after",
  "Before: a per-parcel allocation, map lookup, and rebuild on the hot path. After: one precomputed array indexed in O(1). p50 improves 5.1x, the p99.9 tail improves 14.2x, and output correctness is unchanged (0 mismatches).",
  "Eliminating work is the pattern every other pattern in this catalog should be checked against first, because it is the only one with no trade-off attached. A map lookup and a heap allocation on every parcel is work the original design did without asking whether the inputs were actually fixed per shift; once a chute's dimension classes turn out to be known at startup, the array replacing them is both faster and simpler, not faster at the cost of something else. The tail improvement, 14.2x at p99.9, is larger than the median improvement, 5.1x, because allocation and map lookups are exactly the kind of work whose cost spikes unpredictably under memory pressure or hash collisions; removing them removes a source of tail variance along with the average cost."
);

// ===========================================================================
// Slide 10: Lay out data for the cache
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "Lay out data for the cache",
  [
    "An array-of-structs ledger scatters the fields one operation touches across a wide stride; struct-of-arrays packs each field contiguously, so the cache line fetched is the data actually used.",
    "Ledger layout: AoS to SoA improves p50 about 1.9x. A second fix, padding counters that sit on the same cache line, removes false sharing and improves the contended path about 3.7x.",
    "These two problems look similar, scattered data and shared data, but the fix for one does not fix the other; both come from how memory, not instructions, shapes latency.",
  ],
  "zero-copy-layout-and-false-sharing",
  "Struct-of-arrays packs same-field data contiguously for sequential scans; cache-line padding on hot counters stops independent cores from invalidating each other's line. Ledger p50 improves about 1.9x; the padded counters improve about 3.7x under contention.",
  "Two distinct memory problems share this slide because they are easy to conflate and need different fixes. The array-of-structs to struct-of-arrays change is about locality for sequential access: when an operation only touches one field across many records, array-of-structs forces the cache to load every other field along for the ride, and struct-of-arrays stops paying for data nobody asked for. False sharing is a different problem entirely: two logically independent counters that happen to share a 64-byte cache line will ping-pong that line between cores every time either counter is written, even though the two counters have nothing to do with each other. Padding one onto its own cache line removes the ping-pong, and the 3.7x improvement under contention, rising to about 4.0x at p99.9, shows up specifically because contention is where false sharing's cost concentrates."
);

// ===========================================================================
// Slide 11: The hand-off
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "The hand-off: wait-free beats locked",
  [
    "Handing a parcel's sortation decision from a sensing thread to an actuation thread through a mutex-protected queue means every hand-off can block on the lock.",
    "A wait-free single-producer single-consumer ring buffer removes the lock entirely: the producer writes with a release store, the consumer reads with an acquire load, and neither ever waits on the other.",
    "Measured: p50 10906.745us for the mutex queue versus 714.584us for the wait-free ring, 15.3x faster at the median, with delivery correctness identical: zero dropped, out-of-order, or duplicate parcels in both lanes.",
  ],
  "wait-free-spsc-handoff",
  "A mutex-protected queue serializes every hand-off through a lock; a wait-free SPSC ring uses a release store on push and an acquire load on pop, so the hand-off never blocks. p50 improves 15.3x; delivery accounting is identical in both lanes.",
  "The size of this gap, 15.3x at the median and over 19x at the tail, is specific to a single-producer single-consumer hand-off, which is exactly the shape of a sensing thread passing one decision to one actuation thread. A mutex is not an unreasonable default; it is a reasonable default that happens to cost far more than this specific, narrow hand-off shape requires, because the lock has to defend against concurrent writers that the SPSC ring's contract already rules out by construction. The release-store and acquire-load pair is what makes the ring correct without a lock: the producer's write becomes visible to the consumer exactly when the consumer's load observes it, with no other synchronization needed. Correctness here is proven the same way every pattern in this catalog proves it, by counting: zero dropped, zero out of order, zero duplicates, in both the locked and the lock-free lane."
);

// ===========================================================================
// Slide 12: Exploit concurrency
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "Exploit concurrency: data-parallel over task-parallel",
  [
    "Given the same 750,000us deadline and a 300,000-parcel batch, three strategies: sequential, data-parallel (split the batch across workers), and task-parallel (split the pipeline stages across workers).",
    "Throughput: sequential 50,741 items/s, data-parallel 508,915 items/s (about 10x), task-parallel 202,526 items/s (about 4x).",
    "Only data-parallel clears the deadline for all 300,000 parcels. Task-parallel misses about 48%, and sequential misses about 87%, because a pipeline's stage count caps task-parallel's ceiling while data-parallel scales with worker count.",
  ],
  "exploiting-concurrency-fanout",
  "Splitting the parcel batch across workers (data-parallel) scales with worker count and clears the deadline; splitting the pipeline into stages (task-parallel) is capped by stage count and misses roughly half the batch.",
  "The lesson here is not that parallelism always helps, it is that which axis you split along matters more than the fact of splitting. Task-parallel decomposition, giving each pipeline stage its own worker, is capped by the number of stages in the pipeline: five stages means at most five-way concurrency no matter how many cores are available, and the measured 4x throughput and 48% deadline miss rate reflect exactly that ceiling. Data-parallel decomposition, splitting the batch itself across as many workers as there are cores, scales with hardware rather than with pipeline shape, and it is the only strategy of the three that clears the 750,000 microsecond deadline for every one of the 300,000 parcels. mismatch_count sits at 0 for every lane, which is what lets the throughput comparison be trusted: nothing was dropped or miscounted to get these numbers."
);

// ===========================================================================
// Slide 13: Cache the slow lookup
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "Cache the slow lookup",
  [
    "A dimension-to-chute-class lookup against a Zipf-distributed key space (2048 keys, 128-entry cache) is cheap to cache because a small number of keys account for most of the traffic.",
    "Hit ratios: uncached 0%, FIFO 59.4%, LRU 64.8%, LFU 71.9%, SIEVE 72.7%. SIEVE edges out LFU by 405 hits while costing less to maintain per access.",
    "SIEVE's median latency is 0.055us against the uncached 1.947us, about 35x faster, and it holds the lowest median and p99 of every cache policy measured.",
  ],
  "caching-cache-and-sieve",
  "Four eviction policies against the same Zipf-distributed workload: SIEVE's visited-bit second-chance scan achieves the highest hit ratio (72.7%) and the lowest latency of the four, about 35x faster than no cache at all.",
  "Caching only pays off when access is skewed, and a Zipf distribution with parameter 1.1 is a realistic model of real traffic: a small number of popular dimension classes account for most lookups, which is exactly the shape a 128-entry cache against a 2048-key space is built to exploit. The four eviction policies shown, FIFO, LRU, LFU, and SIEVE, trade implementation complexity for hit ratio in different ways: FIFO is simplest and worst at 59.4%, LRU tracks recency at 64.8%, LFU tracks frequency at 71.9%, and SIEVE's hand-scan with a visited bit edges out LFU's hit ratio while touching less per-access bookkeeping. The headline number, SIEVE's 0.055 microsecond median against the uncached 1.947 microseconds, about 35x, is the payoff of getting a hit ratio in the low seventies against a workload that actually has that much locality to exploit."
);

// ===========================================================================
// Slide 14: Shard per core
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "Shard per core",
  [
    "Partitioning 400,000 events across a 50,000-key space into 22 shards, one per core, removes the single shared lock a naive design would need to protect that keyspace.",
    "Throughput: shared-lock 1,952,102 items/s versus sharded 16,159,404 items/s, about 8.3x. p50 goes from 105059.337us to 21891.279us, about 4.8x; p99 and p99.9 both improve roughly 8.3x. State mismatch stays at 0.",
    "Sharding has a failure mode of its own: a hot key can land disproportionately on one shard. Before rebalancing, two hot keys collide on one shard at 32.12x the load of the quietest shard; after moving one hot key, the ratio drops to 1.00.",
  ],
  "shard-per-core-and-skew",
  "Partitioning by hash key into one shard per core removes a shared lock and multiplies throughput about 8.3x, but a hot key can still overload a single shard (32.12x skew before rebalancing, 1.00 after one key is reassigned).",
  "Sharding is the pattern that scales best in this catalog, 8.3x throughput against a single shared lock, because the whole point of a shard-per-core design is that most operations never contend with each other at all; each core only ever touches its own partition. The number that keeps sharding grounded is the skew measurement: a hash-based partition assumes keys distribute roughly evenly, and real traffic rarely cooperates. Two hot keys landing on the same shard by chance of hashing produces a 32.12x imbalance, one shard doing 32 times the work of the quietest one, which defeats the entire purpose of sharding for that hot path. The fix is not a bigger hash function; it is detecting the hot keys and reassigning one of them to its own shard, which brings the ratio down to 1.00. Sharding without a skew-detection story is a pattern that works until traffic stops being uniform."
);

// ===========================================================================
// Slide 15: Move it off the path
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "Move it off the path",
  [
    "Writing an audit record synchronously, inline with the hot path, means every parcel pays the cost of a disk write before the next parcel can be handled: p50 442.029us.",
    "An async hand-off, batching, and a backpressure policy move that cost off the timed path entirely: p50 drops to 0.970us, 456x smaller, with throughput rising from 2,136.8 to 162,327.8 items/s (about 76x).",
    "Backpressure is the safety valve that keeps this accountable: a 63-slot queue with a 50us wait sheds 1,176 of 20,000 records (5.9%) under real load, and every shed record is accounted for rather than silently lost.",
  ],
  "async-processing-offpath-handoff",
  "Sync-inline writes pay the full disk-write cost on the hot path (p50 442.029us); an off-path hand-off with batching drops the hot-path cost to 0.970us (456x smaller) while a bounded queue sheds load it cannot absorb, accounted for, not silently lost.",
  "Moving work off the hot path is the pattern with the largest single number in this catalog, 456x at the median, and it earns that size: writing to a real SSD synchronously is simply an expensive operation to put on a timed path, and moving it to a background consumer removes essentially all of that cost from the measurement that matters. The two numbers that keep this pattern from being a trick are throughput and backpressure. Off-path throughput, 162,327.8 items per second against sync-inline's 2,136.8, about 76x, shows the background consumer is not just deferring cost, it is processing more. Backpressure is the part that stops this from becoming an unbounded queue that silently drops data under sustained overload: a bounded 63-slot queue with a 50 microsecond wait sheds 1,176 of 20,000 records under real pressure, but every shed record is counted, which is the difference between a designed trade-off and a hidden one. A separate flush-backend comparison shows io_uring's p99.9 of 1296.066us against blocking writev's 6038.691us, about 4.7x tighter, for the write path itself once it is off the hot path."
);

// ===========================================================================
// Slide 16: Tame the host
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "Tame the host",
  [
    "Isolating a core, pinning the thread to it, raising its scheduling class to SCHED_FIFO, and locking its memory with mlockall all attack jitter the operating system introduces, not jitter the algorithm introduces.",
    "These numbers come from a 2-vCPU KVM guest and are VM-shaped: untuned p50/p99/p99.9 (us) 5399/8477/11905; fully tamed 1394/1904/4250. The median drops about 3.9x; the SCHED_FIFO lane's tail is about 6x tighter than untuned.",
    "VM-shaped results are not comparable to bare metal. The point of this pattern is the relative improvement from each tuning step, not the absolute microsecond values.",
  ],
  "taming-the-host-jitter",
  "VM guest, non-comparable to bare metal: untuned p50 5399us drops to 1394us fully tamed, about 3.9x; the RT (SCHED_FIFO) lane's tail is about 6x tighter than untuned. cyclictest wakeup latency improves similarly after CPU isolation.",
  "This pattern sits last in the catalog because it is the substrate every other pattern runs on top of, not a competitor to them: a wait-free ring buffer still has to wake up a thread, and if the scheduler is free to migrate that thread or preempt it for an unrelated process, the ring's own latency floor gets buried under host jitter. The label on this slide matters as much as the numbers: these are VM guest numbers, a 2-vCPU KVM guest, and they are explicitly non-comparable to bare metal, where a dedicated physical core removes a layer of scheduling noise that cannot be isolated away inside a virtual machine. What does transfer is the shape of the improvement: core isolation plus pinning plus SCHED_FIFO plus mlockall drops the median about 3.9x and tightens the real-time lane's tail about 6x relative to untuned, and a separate cyclictest measurement of raw wakeup latency shows the same story after CPU isolation alone. Tame the host when the measured jitter traces back to the scheduler, not when an algorithm is slow."
);

// ===========================================================================
// Slide 17: The catalog as a map
// ===========================================================================
patternSlide(
  "THE CATALOG",
  "The catalog as a map",
  [
    "Each pattern in this catalog targets a specific phase of the scan-to-divert budget: eliminate work and lay out data attack the work itself; the hand-off and exploiting concurrency attack how threads cooperate; caching and sharding attack lookups and shared state; moving work off-path attacks what has to happen before the deadline at all.",
    "Taming the host is not another phase alongside these. It is the substrate every phase runs on: a scheduler that preempts or migrates a thread can erase gains the other nine patterns bought.",
    "Reading the catalog as a map, not a checklist, means picking the pattern whose target phase matches the phase your own profiler points at, not applying all nine in sequence.",
  ],
  "pattern-catalog-budget-map",
  "Nine patterns map onto the phases of one fixed scan-to-divert budget: work, memory layout, hand-off, concurrency, lookups, shared state, and off-path deferral, with host taming as the substrate underneath every phase.",
  "This slide is the payoff for sitting through nine separate patterns: they are not nine independent tricks, they are nine answers to nine different questions about where time in a fixed budget goes. Eliminate work and lay out data for the cache both attack the cost of the work itself, one by removing it, one by making the memory it touches cheaper to fetch. The hand-off and exploiting concurrency both attack coordination between threads, one for a narrow single-producer single-consumer shape, one for splitting a batch across many workers. Caching and sharding both attack a shared resource, one a slow lookup, one shared mutable state, by giving each access path something cheaper or more private to touch. Moving work off-path attacks a different question entirely: does this work need to happen before the deadline at all. And taming the host is not a tenth phase; it is the floor every other pattern's measurement sits on, which is why it closes the catalog rather than sitting in the middle of it."
);

// ===========================================================================
// Slide 18: When a pattern is the wrong reach
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "DISCIPLINE", "When a pattern is the wrong reach");
  addBullets(s, [
    "Eliminate work when the work is redundant or precomputable, not when the work is essential; removing essential computation is a correctness bug wearing a performance patch.",
    "Shard when state partitions cleanly by a stable key; sharding state that needs cross-shard coordination just relocates the lock instead of removing it.",
    "Tame the host only when the measured jitter traces back to the scheduler. Tuning scheduling policy against an algorithm that is simply doing too much work treats a symptom and leaves the cause untouched.",
  ], { fontSize: 17 });
  addNotes(s, "Every pattern in this catalog earns a slide because a real force justifies it in the measured examples, and every one of those same patterns is a bad idea the moment that force is absent. Eliminating work only works when the work was redundant to begin with, the chute-class lookup that turned out to be fixed per shift; applying the same instinct to a computation the business logic actually needs produces code that is fast and wrong. Sharding only removes contention when a key alone determines which shard owns a piece of state with no cross-shard coordination required; state that inherently spans shards, a running total across all keys, just moves the lock from one place to a harder-to-find place. Taming the host fixes jitter the scheduler introduces, core migration, preemption, memory paging; it does nothing for an algorithm that is asymptotically slow, and reaching for SCHED_FIFO before checking whether the hot path itself has quadratic behavior in it is solving the wrong layer of the problem.");
}

// ===========================================================================
// Slide 19: The discipline that ties it together
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "DISCIPLINE", "The discipline that ties it together");
  addBullets(s, [
    "Measure the distribution: p50, p99, p99.9, and a histogram, every time, on every change. A mean is never the answer to how fast is this.",
    "Label the machine. A VM guest, a laptop on powersave, a pinned bare-metal core: the same code produces different absolute numbers on each, and a number without its machine label is not reproducible.",
    "Verify the effect, not the build. A binary that compiles and runs is not evidence a pattern worked; the mismatch and drop counters on every example exist so a measured improvement is also a proven-correct one.",
  ], { fontSize: 17 });
  addNotes(s, "Three habits run under every pattern in this catalog, and they matter more than any individual pattern's code. Measuring the distribution instead of an average is the discipline that exposed the opening slide's lie and that every subsequent pattern slide honors by reporting p50, p99, and p99.9 together rather than picking whichever single number looks best. Labeling the machine is what makes the taming-the-host numbers usable at all: a VM-shaped 1394 microsecond median means something different from a bare-metal 1394 microsecond median, and a reader who does not know which machine produced a number cannot reproduce or trust it. Verifying the effect, not the build, is the reason every example in this guide ships a mismatch counter or a drop counter alongside its latency numbers: a pattern that got dramatically faster by also silently dropping work is not a pattern, it is a bug with good benchmarks.");
}

// ===========================================================================
// Slide 20: Where Rust earns a lane
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "A RUST LANE", "Where Rust earns a lane");
  addBullets(s, [
    "Three chapters in this guide run a Rust lane next to the C++ implementation: the wait-free hand-off, the data-parallel versus task-parallel split, and the off-path async model.",
    "Ownership makes a specific class of bug a compile-time guarantee instead of a runtime discipline: a wait-free ring that cannot alias its producer and consumer halves, a data split that cannot share mutable state across a thread boundary by accident.",
    "The Rust numbers shown earlier, a 389.915us ring median, a 12108.420us data-parallel median, a 0.238us off-path median, are release builds; this book's C++ numbers are an unoptimized Debug preset, so absolute magnitudes are not comparable across languages.",
  ], { fontSize: 17 });
  addNotes(s, "Rust does not appear everywhere in this guide, and it should not: it appears in exactly the three places where ownership is doing real work beyond what idiomatic C++ already does well. The wait-free SPSC ring is the clearest case, because the entire correctness argument for a lock-free structure rests on which thread is allowed to touch which memory and when, and Rust's borrow checker turns that argument into something the compiler verifies rather than something a reviewer has to re-derive from the release and acquire orderings by hand. The data-parallel split benefits the same way: a design that must not let two worker threads share mutable state by accident is a design Rust's ownership model enforces at compile time rather than a design that depends on every future contributor remembering not to add a shared reference. The async off-path model gets the same treatment for its own reason, the lifetime of buffers crossing a hand-off boundary. One number on this slide needs a caveat: the Rust figures are release builds, and this book's C++ baseline is an unoptimized Debug preset chosen for reproducibility and clarity while reading the code, so a reader should never conclude from these numbers that Rust is categorically faster than C++; the comparison was never set up to answer that question.");
}

// ===========================================================================
// Slide 21: Recap / takeaways
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "RECAP", "Takeaways");
  addBullets(s, [
    "The average lies. A mean of 33.373us sat thirty times above the median of 1.085us on the very first measurement in this deck; report percentiles and a histogram, not a single number.",
    "The budget is physical. A 750,000us deadline came from belt speed and distance, not a service-level objective, and coordinated omission showed how a naive harness can hide the tail that actually matters.",
    "The catalog is a budget map. Nine patterns, each targeting a specific phase of the budget, with host taming as the substrate every phase measures against.",
    "Measure first. Every number in this deck came from running the example code against a stated machine, with a correctness counter proving the speedup did not cost anything it did not disclose.",
  ], { fontSize: 17 });
  addNotes(s, "If one slide from this deck should stay pinned above a desk, it is this one. The average lies, demonstrated on slide two with a mean thirty times its own median. The budget is physical, derived from a belt speed and a scan-to-diverter distance rather than negotiated in a planning meeting, and the coordinated omission correction showed exactly how a naive measurement loop can hide the stalls that make that budget hard to hit. The catalog is a map, not a checklist: nine patterns, each addressing a named phase of that one fixed budget, with host taming running underneath all of them rather than beside them. And measure first: every number in this entire deck traces back to a real run of real example code against a stated machine, with a mismatch or drop counter proving the speedup did not trade away correctness to get there. The 201 companion deck picks up from here and shows each of these nine patterns' actual code next to its own measured run.");
}

// ===========================================================================
// Slide 22: References
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "FOR DEEPER COVERAGE", "References and where to read the guide");
  addBullets(s, [
    "Pekka Enberg, Latency: A Practical Guide to Computer Performance (Manning, 2025).",
    "Gil Tene, How NOT to Measure Latency (talk and accompanying wrk2/HdrHistogram material on coordinated omission).",
    "Maurice Herlihy and Nir Shavit, The Art of Multiprocessor Programming (Morgan Kaufmann).",
    "Martin Kleppmann, Designing Data-Intensive Applications (O'Reilly).",
    "The guide: github.com/patterncatalyst/latency-patterns-in-cpp and patterncatalyst.github.io/latency-patterns-in-cpp",
  ], { fontSize: 17 });
  addNotes(s, "Four sources sit behind the measurement discipline and the pattern catalog in this deck. Pekka Enberg's Latency is the closest single book to this guide's own subject and is worth reading end to end for the parts this deck only has time to summarize. Gil Tene's How NOT to Measure Latency is the original, sharpest statement of the coordinated omission problem shown on an earlier slide, and it is worth watching even after reading the summary here. Herlihy and Shavit's The Art of Multiprocessor Programming is the deeper reference behind the wait-free hand-off pattern, covering the full theory of lock-free and wait-free data structures this guide only shows one instance of. Kleppmann's Designing Data-Intensive Applications is the deeper reference behind sharding and partitioning strategy at a scale well beyond one parcel sortation line. The guide itself carries its full bibliography; these four are the ones worth reading first. The repository and the published site are linked here for anyone who wants to run the examples themselves rather than take these numbers on faith.");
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
