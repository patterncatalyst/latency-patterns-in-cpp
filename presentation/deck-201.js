// deck-201.js - "Latency: A Practical Guide in C++" - 201: The Patterns, Measured
// Red Hat-branded 16:9 companion deck. Build: node deck-201.js (from this dir).

"use strict";

const H = require("./deck-helpers.js");
const {
  COLOR, FONT, W, PNG, ASSETS,
  newDeck, addFooter, addContentTitle, addBullets,
  addStatusTable, addCaption, addCodeSlide, addSectionDivider, addNotes,
} = H;

const OUT = "latency-patterns-201-the-patterns-measured.pptx";

const pres = newDeck();
pres.title = "Latency: A Practical Guide in C++ - 201: The Patterns, Measured";
pres.author = "Pattern Catalyst";
pres.company = "Pattern Catalyst";

let pageNum = 0;
let notesCount = 0;

function trackedNotes(slide, text) {
  addNotes(slide, text);
  notesCount += 1;
}

function S() {
  const s = pres.addSlide();
  pageNum += 1;
  addFooter(s, pageNum);
  return s;
}

function divider(code, title, subtitle, notes) {
  const s = pres.addSlide();
  pageNum += 1;
  addSectionDivider(s, code, title, subtitle);
  trackedNotes(s, notes);
}

// A table-of-measured-numbers slide, with the section's figure underneath
// and a one-line trade-off caption. Mirrors addStatusTable's existing
// 3-column shape (metric | value | note) at full slide width.
function measuredSlide(eyebrow, title, rows, figName, tradeoff, notes, opts = {}) {
  const s = S();
  addContentTitle(s, eyebrow, title);
  const rowH = opts.rowH ?? 0.46;
  const tableY = 1.75;
  const tableH = rowH * rows.length;
  addStatusTable(s, rows, {
    y: tableY, h: tableH, rowH,
    colW: opts.colW ?? [2.75, 4.20, 5.14],
  });
  const figY = tableY + tableH + 0.18;
  const figH = Math.max(1.3, 6.35 - figY);
  const figW = 9.40;
  const figX = (W - figW) / 2;
  s.addImage({
    path: `${PNG}/${figName}.png`,
    x: figX, y: figY, w: figW, h: figH,
    sizing: { type: "contain", w: figW, h: figH },
  });
  addCaption(s, tradeoff, 6.42);
  trackedNotes(s, notes);
  return s;
}

// ============================================================================
// COVER
// ============================================================================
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
    { text: "The Patterns,", options: { breakLine: true } },
    { text: "Measured" },
  ], {
    x: 5.95, y: 2.20, w: 6.95, h: 2.65, fontFace: FONT.title, fontSize: 40, bold: true,
    color: COLOR.ink, align: "left", valign: "top", lineSpacingMultiple: 1.08,
  });
  s.addText("201 · Each pattern as problem, code, and a measured distribution", {
    x: 6.00, y: 5.05, w: 6.70, h: 0.75,
    fontFace: FONT.body, fontSize: 18, italic: true, color: COLOR.caption, align: "left", valign: "top",
  });
  try { s.addImage({ path: `${ASSETS}/logo-candidate-2.png`, x: 11.10, y: 6.80, w: 1.55, h: 0.37 }); } catch (e) {}
  trackedNotes(s,
    "This is the deep-dive companion to the 101 deck. Where 101 made the case for measuring a " +
    "distribution instead of a mean, 201 walks seven of the book's patterns one at a time: the problem " +
    "each one targets on the scan-to-divert line, the approach it takes, a real excerpt from the example " +
    "code that ships with the chapter, and the measured before-and-after distribution that proves the " +
    "technique earned its place. Every number on every table slide comes from this repo's own results " +
    "files, labelled with the machine or VM profile that produced it. Two of the seven, wait-free " +
    "synchronization and asynchronous processing, also carry a Rust release-build number as an ownership " +
    "side note, not a cross-language race: the C++ lane in this book runs on an unoptimized Debug preset, " +
    "so the two numbers are not on the same axis.");
}

// ============================================================================
// RECAP
// ============================================================================
{
  const s = S();
  addContentTitle(s, "THE SPINE, RECAPPED", "One metric, one discipline, seven patterns");
  addBullets(s, [
    "Every pattern in this deck is measured against the same spine metric: scan-to-divert, sense then decide then act, timed end to end on one running parcel-sortation line.",
    "The deadline is physical, not a target someone picked: belt speed times the scan-to-diverter distance gives a 750,000us budget a parcel either clears or does not.",
    "Report a distribution, never a mean: p50, p99, p99.9, and a histogram. This book's own baseline run hid an 8ms stall behind a 33.373us mean that the median and the tail both exposed.",
    "Every number carries its machine or VM profile. A bare-metal laptop number and a VM-guest number never sit on the same axis unlabelled, and a mismatch count of 0 is how each lane proves it stayed correct, not just faster.",
  ], { fontSize: 17 });
  trackedNotes(s,
    "Keep this slide on screen only long enough to re-anchor the room: scan-to-divert is sense, decide, " +
    "act, and the budget comes from the belt's own physics, 2.0 meters per second over a 1.5 meter scan-" +
    "to-diverter run, not a number someone picked to look good. Every pattern that follows gets judged " +
    "against that one deadline. The measurement discipline matters as much as the deadline itself: a mean " +
    "reported as if it were a latency is the single most common way a real stall gets hidden, and this " +
    "book's own baseline run proved it by hiding an 8-millisecond stall behind a mean under 34 " +
    "microseconds. Every table in this deck reports p50, p99, and p99.9, labels the hardware it ran on, " +
    "and shows a mismatch count proving the faster lane still does the correct thing.");
}

// ============================================================================
// THE RUNNING EXAMPLE, IN CODE
// ============================================================================
{
  const s = S();
  addCodeSlide(s, "THE RUNNING EXAMPLE", "Timing the spine: sense to act", "C++23",
    [
      "// RecordingProbe adapts the line simulator's sense/decide/act",
      "// callbacks to the shared LatencyRecorder. One instance serves",
      "// the whole run.",
      "class RecordingProbe : public line_simulator::ScanToDivertProbe {",
      "public:",
      "    void on_sense(const Parcel&, Clock::time_point at) override {",
      "        sense_at_ = at;",
      "    }",
      "    void on_act(const Parcel&, Clock::time_point at) override {",
      "        recorder_.record(at - sense_at_);",
      "    }",
      "private:",
      "    measure::LatencyRecorder& recorder_;",
      "    Clock::time_point sense_at_;",
      "};",
      "",
      "// main.cpp: percentiles, never a mean, read back out of the",
      "// recorder.",
      "const double p50_us  = recorder.percentile(50)   * 1e6;",
      "const double p99_us  = recorder.percentile(99)   * 1e6;",
      "const double p999_us = recorder.percentile(99.9) * 1e6;",
    ],
    "sense_at_ belongs to this parcel alone: the line simulator runs each parcel's three callbacks back to back before starting the next.",
    { fontSize: 11 });
  trackedNotes(s,
    "Every chapter in this book instruments the identical span through this identical adapter. on_sense " +
    "stamps the moment a parcel's barcode scan starts; on_act stamps the moment the divert actually fires; " +
    "the difference between the two is the one number this book's every lane is measured against. The " +
    "class leaves on_decide unwired here: the full sense-to-act span is the headline metric, " +
    "and a later chapter that needs the decide boundary on its own gets it from the same interface. Land " +
    "on the percentile calls at the bottom: percentile(50), percentile(99), and percentile(99.9) are the " +
    "three numbers every table slide in this deck reports, and nowhere in this file does a mean get " +
    "written to a results file as if it were a latency.");
}

// ============================================================================
// SECTION 01: ELIMINATING WORK
// ============================================================================
divider("01", "Eliminating work",
  "Three wastes on the decode path, removed, with the identical divert decision proven unchanged.",
  "The scan stage's decode path has to turn a barcode into a divert decision on every single parcel, " +
  "and the realistic, unoptimized version of that path pays three costs most code never questions: a " +
  "heap allocation to round-trip the decode key through a byte buffer, a hash-map lookup to resolve the " +
  "chute, and a from-scratch rebuild of a table that never changes across a run. None of those three " +
  "costs changes the answer; a property test proves the after lane picks the identical chute for every " +
  "barcode either lane sees. What changes is only how expensive getting there is, and the measured effect " +
  "concentrates hardest exactly where it matters most: the far tail.");

{
  const s = S();
  addCodeSlide(s, "ELIMINATING WORK", "One array index instead of three wastes", "C++23",
    [
      "AfterScanStage::AfterScanStage(std::shared_ptr<ScanToDivertProbe> probe)",
      "    : probe_(std::move(probe)), divert_table_(build_manifest_table()) {",
      "    for (int i = 0; i < chute_count; ++i) {",
      "        zone_multipliers_[i] = manifest_zone_multiplier_for_chute(i);",
      "    }",
      "}",
      "",
      "const int decode_key = decode_key_for_barcode(parcel.barcode);",
      "",
      "// Fixed #1 and #2: no byte-buffer round trip, and one direct",
      "// array index instead of a hash-map lookup.",
      "int chute = divert_table_[decode_key];",
      "",
      "// Fixed #3: zone_multipliers_ was built once, in the",
      "// constructor, not rebuilt on every parcel.",
    ],
    "divert_table_ and zone_multipliers_ are both std::array, built once; the before lane rebuilds a std::unordered_map and a table on every parcel.",
    { fontSize: 11 });
  trackedNotes(s,
    "Walk the constructor first: divert_table_ and zone_multipliers_ both get built exactly once, when " +
    "AfterScanStage is constructed, not once per parcel the way the before lane's unordered_map and zone " +
    "table do. The hot path itself, operator(), shrinks to a decode call plus one direct array index. " +
    "decode_key_for_barcode is the same decode both lanes share; nothing about the barcode parsing " +
    "changes. The payoff is not a clever trick, it is removing three repeated setup costs from a path " +
    "that runs once per parcel on a belt that does not wait. A property test cross-checks both lanes " +
    "against every barcode and confirms chute_mismatches is zero before the measured numbers mean " +
    "anything.");
}

measuredSlide(
  "ELIMINATING WORK · MEASURED",
  "The tail shrinks the most",
  [
    { code: "p50", name: "0.596 → 0.116 us (5.1x)", purpose: "Median scan-to-divert cost, before vs after" },
    { code: "p99", name: "0.910 → 0.189 us (4.8x)", purpose: "99th-percentile cost" },
    { code: "p99.9", name: "3.619 → 0.254 us (14.2x)", purpose: "Far-tail cost, the biggest win" },
    { code: "chute_mismatches", name: "0", purpose: "After lane always picks the identical chute" },
  ],
  "eliminating-work-before-after",
  "The win concentrates in the tail: removing an allocation and a hash lookup pays off most where a stall would blow the budget.",
  "The shape of this result is the lesson, not just the size of it. p50 improves 5.1x, p99 improves 4.8x, " +
  "but p99.9 improves 14.2x, which means the parcels that were already running slowest, the ones closest " +
  "to actually blowing the 750,000us deadline, are exactly the ones that benefit most from removing an " +
  "allocation and a hash lookup from the hot path. An allocator or a hash table's worst case is rare but " +
  "real, and eliminating it removes a source of tail variance the median alone would never reveal. " +
  "chute_mismatches staying at zero is what makes the speed claim trustworthy: the after lane is not just " +
  "faster, it is provably making the same decision every time."
);

// ============================================================================
// SECTION 02: WAIT-FREE SYNCHRONIZATION
// ============================================================================
divider("02", "Wait-free synchronization",
  "A bounded-step ring buffer replaces a blocking mutex handoff between two threads.",
  "A single producer and a single consumer need to hand items off without either one ever blocking the " +
  "other for an unbounded time. A mutex-protected queue works, but a thread that cannot get the lock " +
  "waits for an unknown duration, which is exactly the coordinated-omission risk this book's measurement " +
  "discipline exists to catch. A fixed-capacity SPSC ring buffer with carefully placed memory_order " +
  "arguments bounds every call to a fixed number of steps regardless of what the other side is doing: " +
  "wait-free, not lock-free, because neither try_push nor try_pop ever retries internally.");

{
  const s = S();
  addCodeSlide(s, "WAIT-FREE SYNCHRONIZATION", "A release store and an acquire load, nothing else", "C++23",
    [
      "bool try_push(T value) noexcept {",
      "    const std::size_t tail = tail_.load(std::memory_order_relaxed);",
      "    const std::size_t next = advance(tail);",
      "    if (next == head_.load(std::memory_order_acquire)) {",
      "        return false;  // full",
      "    }",
      "    slots_[tail] = value;",
      "    tail_.store(next, std::memory_order_release);",
      "    return true;",
      "}",
      "",
      "bool try_pop(T& out) noexcept {",
      "    const std::size_t head = head_.load(std::memory_order_relaxed);",
      "    if (head == tail_.load(std::memory_order_acquire)) {",
      "        return false;  // empty",
      "    }",
      "    out = slots_[head];",
      "    head_.store(advance(head), std::memory_order_release);",
      "    return true;",
      "}",
    ],
    "Neither call blocks, spins, or takes a lock; a release store pairs with the other side's acquire load to publish the slot write.",
    { fontSize: 11 });
  trackedNotes(s,
    "Point at the two memory_order arguments that are doing the real work. try_push's acquire load of " +
    "head_ is what guarantees the slot it is about to overwrite is one the consumer has actually finished " +
    "reading; try_push's release store of tail_ is what guarantees the consumer's next acquire load of " +
    "tail_ also sees the slot write that happened right before it, in program order. try_pop is the exact " +
    "mirror image in the other direction. head_ and tail_ each get their own cache line through " +
    "hardware_destructive_interference_size alignment, so the producer writing one and the consumer " +
    "writing the other never invalidate each other's cache line, the same false-sharing lesson the " +
    "previous chapter's padded counters taught. Neither function loops, retries, or blocks; a caller that " +
    "needs delivery is the one who decides whether to retry, the ring itself never waits on anything.");
}

measuredSlide(
  "WAIT-FREE SYNCHRONIZATION · MEASURED",
  "A blocking handoff versus one that never waits",
  [
    { code: "p50", name: "10906.745 → 714.584 us (15.3x)", purpose: "Mutex queue vs wait-free ring" },
    { code: "p99", name: "16819.617 → 875.431 us (19.2x)", purpose: "Tail hand-off cost" },
    { code: "p99.9", name: "16926.163 → 1004.058 us (16.9x)", purpose: "Far-tail hand-off cost" },
    { code: "loss / reorder / dup", name: "0 / 0 / 0", purpose: "Both lanes preserve every item, in order" },
    { code: "Rust p50 (release)", name: "389.915 us", purpose: "Not comparable to this book's Debug preset" },
  ],
  "wait-free-spsc-handoff",
  "A bounded ring beats a mutex at every percentile; the Rust number is a release build and not comparable to this book's Debug preset.",
  "The mutex lane is not a strawman, it is a correct, ordinary implementation, and it still loses by more " +
  "than an order of magnitude at every percentile this book measures, because a blocked thread's wake-up " +
  "cost dwarfs anything the ring buffer pays. dropped, out_of_order, and duplicate all read zero in both " +
  "lanes, which is the correctness floor a wait-free structure has to clear before its speed means " +
  "anything. The Rust number belongs to a different conversation: it is a release build measured for the " +
  "ownership lesson this chapter's Rust lane exists to teach, compiler-checked borrow discipline instead " +
  "of a hand-verified memory_order argument, not a race against the C++ lane, which this book " +
  "runs on its unoptimized Debug preset. Say that distinction out loud every time this " +
  "number appears; it is the one place in this deck two languages share a slide."
);

// ============================================================================
// SECTION 03: EXPLOITING CONCURRENCY
// ============================================================================
divider("03", "Exploiting concurrency",
  "Splitting one batch across jthreads with a fixed slice beats routing it through a shared queue.",
  "A 300,000-parcel batch has to clear its 750,000us deadline, and a single thread classifying every " +
  "parcel one at a time cannot get there. Two ways to spread the work across cores exist in this chapter: " +
  "split the batch into contiguous slices up front, one std::jthread per slice, or submit one task per " +
  "parcel to a shared thread pool and let it schedule dynamically. Both are race-free, because neither " +
  "approach ever lets two threads write the same output index, but the two differ sharply in how much " +
  "coordination overhead each one pays, and that difference decides whether the deadline gets cleared or " +
  "missed.");

{
  const s = S();
  addCodeSlide(s, "EXPLOITING CONCURRENCY", "Splitting the batch across jthreads, no lock", "C++23",
    [
      "const std::size_t chunk = (n + worker_count - 1) / worker_count;",
      "std::vector<std::jthread> workers;",
      "for (std::size_t w = 0; w < worker_count; ++w) {",
      "    const std::size_t begin = w * chunk;",
      "    const std::size_t end = std::min(n, begin + chunk);",
      "    if (begin >= end) continue;",
      "    workers.emplace_back([&, begin, end] {",
      "        for (std::size_t i = begin; i < end; ++i) {",
      "            result.resolved_chutes[i] = classify(parcels[i], chutes);",
      "            result.completion_us[i] = micros_since(start);",
      "        }",
      "    });",
      "}",
      "// every jthread joins here; each touched only its own",
      "// [begin, end) slice",
    ],
    "No slice ever writes another slice's output index, so nothing here needs a lock or an atomic to stay correct.",
    { fontSize: 11 });
  trackedNotes(s,
    "The slice boundaries, begin and end, are computed once, up front, from worker_count, and every " +
    "jthread only ever touches its own [begin, end) range of result.resolved_chutes and " +
    "result.completion_us. That disjointness is what removes the need for any lock or atomic: two threads " +
    "writing to different elements of the same std::vector concurrently is race-free, because a std::vector " +
    "does not protect its elements, only its own size and capacity, and nothing here resizes it while the " +
    "workers run. The destructor of the workers vector, at the closing brace, blocks until every jthread " +
    "joins, which is the same RAII-backed join discipline as this book's thread pool. Compare this fixed, " +
    "decided-up-front split against the task-parallel lane's dynamic scheduling on the next slide; the " +
    "forces, not familiarity, decide which one a given workload should reach for.");
}

measuredSlide(
  "EXPLOITING CONCURRENCY · MEASURED",
  "Data-parallel clears the deadline, task-parallel does not",
  [
    { code: "sequential", name: "50,741 items/s", purpose: "Misses the deadline on ~87% of parcels" },
    { code: "data-parallel", name: "508,915 items/s (~10x)", purpose: "Clears the deadline for all 300,000 parcels" },
    { code: "task-parallel", name: "202,526 items/s (~4x)", purpose: "Misses the deadline ~48% of the time" },
    { code: "mismatch_count", name: "0", purpose: "Every lane resolves the identical chute" },
  ],
  "exploiting-concurrency-fanout",
  "Splitting work across cores clears the deadline; routing it through a shared queue costs enough overhead to miss it half the time.",
  "Three lanes, one correctness floor: mismatch_count is zero across all three, so every number above is a " +
  "speed comparison between lanes that all compute the identical answer. The sequential lane misses the " +
  "750,000us deadline on roughly 87 percent of 300,000 parcels, which is the baseline every parallel " +
  "approach has to beat. The data-parallel lane's fixed, up-front slice split gets roughly 10x throughput " +
  "and clears the deadline for every single parcel in the batch. The task-parallel lane, submitting one " +
  "task per parcel to a shared pool, only reaches about 4x and still misses the deadline on roughly 48 " +
  "percent of parcels, because the pool's shared queue and per-task scheduling overhead eat into exactly " +
  "the budget this workload cannot spare. The lesson is concrete: a fixed slice known up front beats " +
  "dynamic per-item scheduling when the per-item work is this small and this uniform."
);

// ============================================================================
// SECTION 04: CACHING
// ============================================================================
divider("04", "Caching",
  "SIEVE's hand scan and visited bit beat LRU, LFU, and FIFO on both hit ratio and tail latency.",
  "Caching a routing decision the line has already computed once avoids re-deriving it on every repeat " +
  "lookup, and which eviction policy a cache uses decides both how often it hits and how much a hit or a " +
  "miss costs. This chapter measures four eviction policies against the same Zipf-distributed key space " +
  "and the same fixed capacity: FIFO, LRU, LFU, and SIEVE. SIEVE is the newest of the four, built from one " +
  "bit per entry and a single moving hand, and it is the only one of the four that wins on hit ratio and " +
  "tail latency at the same time instead of trading one for the other.");

{
  const s = S();
  addCodeSlide(s, "CACHING", "SIEVE's hand: a visited bit, a second chance", "C++23",
    [
      "template <typename Loader>",
      "CacheResult get_or_insert(int key, Loader loader) {",
      "    if (auto found = index_.find(key); found != index_.end()) {",
      "        found->second->visited = true;  // SIEVE's only hit cost",
      "        return CacheResult{.value = found->second->value, .hit = true};",
      "    }",
      "    const int value = loader(key);",
      "    if (index_.size() >= capacity_) evict();",
      "    entries_.push_front(Entry{.key = key, .value = value, .visited = false});",
      "    index_[key] = entries_.begin();",
      "    return CacheResult{.value = value, .hit = false};",
      "}",
      "",
      "void evict() {",
      "    auto candidate = (hand_ == entries_.end()) ? std::prev(entries_.end()) : hand_;",
      "    while (candidate->visited) {",
      "        candidate->visited = false;",
      "        candidate = step_toward_front(candidate);",
      "    }",
      "    hand_ = (candidate == entries_.begin()) ? entries_.end() : std::prev(candidate);",
      "    index_.erase(candidate->key);",
      "    entries_.erase(candidate);",
      "}",
    ],
    "A hit only flips a bit; eviction gives a visited entry one second chance before it becomes the victim.",
    { fontSize: 10 });
  trackedNotes(s,
    "A hit's entire cost is found->second->visited = true, one bool write, no list reordering the way LRU " +
    "needs on every single hit. The eviction walk is where SIEVE earns its name: the hand starts where the " +
    "last eviction left off, not at the back every time, and any entry it finds with visited still set " +
    "gets its bit cleared and a second chance rather than being evicted on this pass. The entry the hand " +
    "finally lands on with visited already clear is the one that gets evicted, and the hand parks itself " +
    "one step before that entry so the next eviction resumes the scan instead of rescanning ground it " +
    "already cleared. The insertion queue itself never reorders on a hit, which is the structural reason " +
    "SIEVE's fast path stays cheap even as its hit ratio beats LRU and LFU on this Zipf-distributed " +
    "workload.");
}

measuredSlide(
  "CACHING · MEASURED",
  "A higher hit ratio and a lower tail, together",
  [
    { code: "hit ratio", name: "0 / 59.4 / 64.8 / 71.9 / 72.7%", purpose: "uncached, FIFO, LRU, LFU, SIEVE" },
    { code: "SIEVE p50", name: "0.055 vs 1.947 us (~35x)", purpose: "Lowest median and p99 of the five lanes" },
    { code: "SIEVE vs LFU", name: "+405 hits", purpose: "Highest ratio at the lowest per-hit cost" },
    { code: "memoization", name: "0.293 → 0.038 us (7.7x)", purpose: "Dimension cache: 99.95% hit, 0 mismatch" },
  ],
  "caching-cache-and-sieve",
  "SIEVE wins on both axes at once: the highest hit ratio and the lowest tail, from a single bit per entry.",
  "A Zipf 1.1 key space over 2048 keys with a 128-entry cache is heavily skewed, the same shape a " +
  "real routing workload tends to have: a small number of keys account for most of the traffic. Against " +
  "that workload SIEVE reaches 72.7 percent hit ratio, ahead of LFU's 71.9, LRU's 64.8, and FIFO's 59.4, " +
  "while also posting the lowest median and p99 latency of all four real caches, because its hit path " +
  "never touches the insertion order and its eviction scan reuses the hand's position across calls instead " +
  "of rescanning from scratch. 405 more hits than LFU, at a fraction of LFU's per-access bookkeeping, is " +
  "the concrete number behind that claim. The memoization row is a second, smaller cache in the same " +
  "chapter, dimension measurements mapped to a size class, and its 99.95 percent hit ratio with zero " +
  "mismatch shows the same idea paying off even at a much smaller scale."
);

// ============================================================================
// SECTION 05: SHARD-PER-CORE PARTITIONING
// ============================================================================
divider("05", "Shard-per-core partitioning",
  "Independent shards with no shared lock turn contention into throughput, and skew is fixable.",
  "A single shared mutex protecting one tracking map means every core serializes through the same lock " +
  "regardless of which barcode it actually saw, which caps throughput at whatever one lock can push " +
  "through. Partitioning the tracking state into independent shards, each with its own map, queue, and " +
  "worker thread, removes the shared lock entirely: nothing is shared across shards, not even a lock, and " +
  "a router decides up front which shard owns which barcode. The remaining risk is skew, a small number of " +
  "hot keys landing on the same shard, and this chapter also measures how much one key reassignment fixes " +
  "it.");

{
  const s = S();
  addCodeSlide(s, "SHARD-PER-CORE PARTITIONING", "One hand-off for a whole slice, not one per item", "C++23",
    [
      "void ShardedTrackerPool::submit_batch(std::size_t shard_index,",
      "                                      std::vector<BatchItem> batch) {",
      "    if (batch.empty()) return;",
      "    const std::size_t count = batch.size();",
      "    {",
      "        std::scoped_lock lock(queue_mutexes_[shard_index]);",
      "        queues_[shard_index].push(std::move(batch));",
      "        submitted_counts_[shard_index] += count;",
      "    }",
      "    not_empty_[shard_index].notify_one();",
      "}",
    ],
    "One lock, one push, one notify for the whole slice, instead of paying that cost once per item.",
    { fontSize: 11 });
  trackedNotes(s,
    "Compare this against calling submit() once per item: each call would take queue_mutexes_[shard_index] " +
    "separately, push a single-item batch, and notify separately, paying the lock-and-notify cost once per " +
    "observation instead of once per batch. submit_batch takes that same lock exactly once, pushes the " +
    "entire slice as one Task, and notifies once, regardless of whether the slice holds one observation or " +
    "a thousand. The shard's own worker thread is the only thread that ever touches that shard's map, so " +
    "the map itself needs no lock at all; queue_mutexes_ protects only the queue of pending batches between " +
    "the submitting thread and the one worker that drains it. This is the same batching discipline the " +
    "asynchronous-processing chapter applies to its event loop: route a whole unit of work in one hand-off, " +
    "not one hand-off per item inside it.");
}

measuredSlide(
  "SHARD-PER-CORE PARTITIONING · MEASURED",
  "No shared lock, and no more hot-key skew",
  [
    { code: "throughput", name: "1,952,102 → 16,159,404/s (8.3x)", purpose: "Shared lock vs sharded, 22 shards" },
    { code: "p50", name: "105059.337 → 21891.279 us (4.8x)", purpose: "Median completion time" },
    { code: "p99 / p99.9", name: "~8.3x tighter", purpose: "Tail scales with the throughput win" },
    { code: "state mismatch", name: "0", purpose: "Matches the shared-lock baseline" },
    { code: "hot-key skew", name: "32.12x → 1.00", purpose: "After moving one hot key to another shard" },
  ],
  "shard-per-core-and-skew",
  "Removing the one shared lock turns per-core contention into per-core throughput; reassigning one hot key finishes the job.",
  "400,000 events over a 50,000-key space, routed across 22 shards: the sharded lane pushes 8.3x the " +
  "shared-lock baseline's throughput, because every shard's worker drains its own queue and touches its " +
  "own map with no other thread ever contending for it. state mismatch holds at zero, meaning the final " +
  "tracked state the sharded pool produces is identical to what the single shared-lock tracker would have " +
  "produced, so this is a pure concurrency win, not a different answer arrived at faster. The skew number " +
  "is the part worth lingering on: before any fix, two hot keys collide on the same shard and that shard " +
  "runs 32.12 times busier than the quietest one, which is a sharding scheme's real failure mode, uneven " +
  "load rather than a missing lock. Moving just one of those two hot keys to a different shard brings that " +
  "ratio to 1.00, proof that the fix for skew is a routing decision, not a rearchitecture.",
  { colW: [2.60, 4.60, 4.89] }
);

// ============================================================================
// SECTION 06: ASYNCHRONOUS PROCESSING
// ============================================================================
divider("06", "Asynchronous processing",
  "The hot path enqueues two atomics and returns; a background event loop owns the write.",
  "Writing an audit record synchronously, on the same thread that just decided a parcel's divert, means " +
  "the hot path pays for a write it does not need to wait for. Moving that write off path means the hot " +
  "path only has to hand the record to a bounded queue and return, and a background thread, multiplexing " +
  "an epoll_wait over the queue's eventfd and a timerfd, drains and flushes batches on its own schedule. " +
  "The one place the hot path can still pay a real cost is backpressure: if the queue is full, the caller " +
  "waits, bounded, and the queue sheds with accounting rather than blocking forever.");

{
  const s = S();
  addCodeSlide(s, "ASYNCHRONOUS PROCESSING", "Two atomics on the hot path, nothing else", "C++23",
    [
      "bool push_with_backpressure(T value, std::chrono::microseconds max_wait) {",
      "    const std::size_t tail = tail_.load(std::memory_order_relaxed);",
      "    const std::size_t next = advance(tail);",
      "    if (next == head_.load(std::memory_order_acquire)) {",
      "        std::unique_lock lock(backpressure_mutex_);",
      "        const bool made_room = backpressure_cv_.wait_for(",
      "            lock, max_wait, [&] { return next != head_.load(std::memory_order_acquire); });",
      "        if (!made_room) {",
      "            shed_count_.fetch_add(1, std::memory_order_relaxed);",
      "            return false;",
      "        }",
      "    }",
      "    slots_[tail] = std::move(value);",
      "    tail_.store(next, std::memory_order_release);",
      "    signal_consumer();",
      "    return true;",
      "}",
    ],
    "When there is room, the fast path touches only tail_ and head_; the blocking branch only runs once the ring is actually full.",
    { fontSize: 10 });
  trackedNotes(s,
    "The fast path, room available, touches exactly two atomics: a relaxed load of tail_ and an acquire " +
    "load of head_, then the slot write and a release store of tail_. That is the entire cost the hot path " +
    "pays when the background consumer is keeping up, no lock, no condition variable, no syscall. The " +
    "bounded wait only runs once next equals head_, meaning the ring is full; even then, the " +
    "caller waits at most max_wait before giving up and incrementing shed_count_ rather than blocking " +
    "indefinitely, which is the backpressure contract this chapter names explicitly: a bound, not an " +
    "unbounded retry loop. On the other side, EventLoopConsumer's background thread epoll_waits on this " +
    "queue's eventfd alongside a timerfd, so a batch flushes once it is full or once max_batch_delay has " +
    "passed, whichever comes first, one thread multiplexing two independent readiness sources with no " +
    "busy-poll.");
}

measuredSlide(
  "ASYNCHRONOUS PROCESSING · MEASURED",
  "The write leaves the hot path entirely",
  [
    { code: "p50", name: "442.029 → 0.970 us (456x)", purpose: "Sync-inline vs off-path enqueue" },
    { code: "throughput", name: "2,136.8 → 162,327.8 items/s (76x)", purpose: "20,000 parcels, real SSD" },
    { code: "off-path p99.9", name: "461.725 us", purpose: "About half sync-inline's p99 of 920.049 us" },
    { code: "backpressure shed", name: "1,176 / 20,000 (5.9%)", purpose: "63-slot queue, 50us wait, fully accounted" },
    { code: "io_uring vs writev", name: "1296.066 vs 6038.691 us (4.7x)", purpose: "Flush-backend p99.9 comparison" },
    { code: "Rust p50 (release)", name: "0.238 us", purpose: "Not comparable across languages" },
  ],
  "async-processing-offpath-handoff",
  "Moving the write off the hot path turns a 442us wait into a 970ns enqueue; shedding under backpressure is accounted for, not silent.",
  "20,000 parcels against a real SSD, not a tmpfs stand-in: sync-inline pays 442.029us at the median " +
  "because the hot path thread blocks on the write itself; the off-path lane pays 0.970us because it only " +
  "enqueues. That is a 456x median improvement and a 76x throughput improvement, and the off-path lane's " +
  "own p99.9, 461.725us, is still about half the sync lane's p99, so the off-path tail is tighter even " +
  "before counting the median win. Backpressure sheds 1,176 of 20,000 records under a tight " +
  "63-slot queue and a 50-microsecond wait, and every one of those 1,176 is accounted for in shed_count_, " +
  "never silently dropped. Swapping the flush backend from blocking writev to io_uring tightens p99.9 by " +
  "4.7x on top of all of this. The Rust number is the same ownership side note as the wait-free chapter: a " +
  "release build measured for its own lesson, not a cross-language race against this book's Debug preset.",
  { colW: [2.60, 4.60, 4.89] }
);

// ============================================================================
// SECTION 07: TAMING THE HOST
// ============================================================================
divider("07", "Taming the host",
  "Pinning, real-time priority, and locked memory, each applied and measured on its own in a VM guest.",
  "Every technique before this one assumed the host underneath the program was not actively working " +
  "against it. Taming the host is where that assumption gets tested: CPU affinity, SCHED_FIFO real-time " +
  "priority, and mlockall memory locking each reduce a different source of host-level jitter, scheduling " +
  "noise, preemption, and page faults, and this chapter measures each one applied alone and all applied " +
  "together. Every number here comes from a throwaway VM guest, never the development host itself, and " +
  "every wrapper reports whether it actually applied rather than throwing when a privilege is missing.");

{
  const s = S();
  addCodeSlide(s, "TAMING THE HOST", "A status back, never a throw or an abort", "C++23",
    [
      "TuningResult apply_cpu_affinity(std::span<const int> cpus) {",
      "    if (cpus.empty()) {",
      "        return TuningResult{.applied = false, .detail = \"not applied: no CPUs requested\"};",
      "    }",
      "    cpu_set_t cpu_set;",
      "    CPU_ZERO(&cpu_set);",
      "    for (const int cpu : cpus) {",
      "        CPU_SET(cpu, &cpu_set);",
      "    }",
      "    const int result = pthread_setaffinity_np(pthread_self(), sizeof(cpu_set), &cpu_set);",
      "    if (result != 0) {",
      "        return TuningResult{.applied = false, .detail = syscall_failure(\"pthread_setaffinity_np\", result)};",
      "    }",
      "    return TuningResult{.applied = true, .detail = \"ok\"};",
      "}",
      "// apply_realtime_scheduling() and apply_memory_locking() return the",
      "// same TuningResult shape: EPERM or ENOSYS on an unprivileged host",
      "// becomes \"not applied, with a reason,\" never a throw or an abort.",
    ],
    "This unprivileged host always reports not-applied with a reason; the lowlat-* VM lab is where these wrappers actually take effect.",
    { fontSize: 10 });
  trackedNotes(s,
    "Every tuning wrapper in this chapter returns the same TuningResult shape: a bool and a detail string, " +
    "never a thrown exception. That is a chosen contract, not an oversight: this repo's own rule is " +
    "that no script here may touch the host's scheduler, memory locking, or CPU affinity directly, so " +
    "SCHED_FIFO and mlockall are expected to come back EPERM on an unprivileged developer machine, and " +
    "'not applied, with a reason' has to be a normal, testable outcome rather than a crash. All privileged " +
    "and real-time work actually runs inside a throwaway lowlat-* KVM guest, never on the machine the book " +
    "is written on. A lane report always carries this status alongside its latency numbers, so a reader " +
    "comparing lanes can see directly whether a given tuning step actually took effect on whatever host " +
    "produced the numbers in front of them.");
}

measuredSlide(
  "TAMING THE HOST · MEASURED",
  "A VM guest's jitter, tuned lane by lane",
  [
    { code: "VM guest profile", name: "2-vCPU KVM guest", purpose: "Applies to every row below, not bare metal" },
    { code: "burst untuned", name: "5399 / 8477 / 11905 us", purpose: "p50 / p99 / p99.9, no tuning applied" },
    { code: "burst pinned", name: "1391 / 1526 / 4195 us", purpose: "CPU affinity only" },
    { code: "burst RT (FIFO)", name: "1389 / 1488 / 1880 us", purpose: "Tightest tail of the five lanes, ~6x untuned" },
    { code: "burst mlock", name: "1394 / 2377 / 4247 us", purpose: "Memory locked and prefaulted" },
    { code: "burst all-tamed", name: "1394 / 1904 / 4250 us", purpose: "Every tuning lane applied together" },
    { code: "cyclictest", name: "p50 5→19, max 5481→4630 us", purpose: "p99 866→487 us, tail tightens" },
  ],
  "taming-the-host-jitter",
  "Every number here is a 2-vCPU KVM guest, not bare metal; pinning and RT priority close most of the gap untuned scheduling leaves open.",
  "Say the VM label out loud every time this slide comes up: every number is a 2-vCPU KVM guest's result, " +
  "non-comparable to any bare-metal number elsewhere in this deck. Against its own untuned baseline, " +
  "pinning alone drops the median from 5399us to 1391us, and SCHED_FIFO's real-time priority posts the " +
  "tightest tail of the five lanes, a p99.9 roughly 6x tighter than untuned. mlockall and the all-tamed " +
  "lane both land close to the pinned and RT numbers, each dropping the median about 3.9x versus untuned. " +
  "cyclictest tells a smaller story: CPU isolation drops p99 wakeup latency from 866 to " +
  "487 microseconds and tightens the max, but p50 actually rises slightly, from 5 to 19 microseconds, " +
  "which is the real trade-off isolation makes, a little median cost for a meaningfully tighter tail. None " +
  "of this generalizes to bare metal without remeasuring there.",
  { rowH: 0.40 }
);

// ============================================================================
// THE CATALOG AS A DECISION TOOL
// ============================================================================
measuredSlide(
  "THE CATALOG AS A DECISION TOOL",
  "Each pattern against the phase it protects",
  [
    { code: "Eliminating work", name: "sense → decide", purpose: "Drops a per-parcel allocation, hash lookup, rebuild" },
    { code: "Wait-free sync", name: "decide → act", purpose: "Replaces a blocking mutex handoff with a bounded ring" },
    { code: "Exploiting concurrency", name: "decide", purpose: "Spreads the classify step across cores" },
    { code: "Caching", name: "decide", purpose: "Skips re-deriving a decision the line already made" },
    { code: "Shard-per-core", name: "decide (state)", purpose: "Removes the one shared lock every core used" },
    { code: "Asynchronous processing", name: "act", purpose: "Moves the audit write off the hot path entirely" },
    { code: "Taming the host", name: "sense/decide/act", purpose: "Host jitter can blow the budget in any phase" },
  ],
  "pattern-catalog-budget-map",
  "Pick the technique by where the time actually goes in sense, decide, or act, not by the pattern's name.",
  "Use this slide as the index, not a new claim: every row names a pattern already walked through in this " +
  "deck and the one phase of scan-to-divert, sense, decide, or act, where it removes cost from the budget. " +
  "Eliminating work and caching both target the decide phase from different angles, one by removing setup " +
  "cost from a decision, the other by skipping the decision entirely on a repeat. Wait-free synchronization " +
  "sits at the decide-to-act boundary, where a decision has to reach the thread that will act on it. " +
  "Asynchronous processing is the only pattern here that targets act directly, moving a write that has " +
  "nothing to do with the divert decision off the path entirely. Taming the host is the outlier: it is not " +
  "a technique inside any one phase, it is the host-level condition that can blow the budget in any of the " +
  "three if left untuned. The question worth asking of any new latency problem is the same one this table " +
  "answers for seven patterns already: which phase is actually spending the budget.",
  { rowH: 0.40, colW: [3.60, 2.35, 6.14] }
);

// ============================================================================
// REFERENCES
// ============================================================================
{
  const s = S();
  addContentTitle(s, "FOR DEEPER COVERAGE", "Reading list and guide links");
  addBullets(s, [
    "Enberg, Latency (Manning, 2025): the chapter-arc and coverage reference behind this book's organization. Every example here is designed from the technique itself, never ported from this or any other source.",
    "Repo: github.com/patterncatalyst/latency-patterns-in-cpp",
    "Site: patterncatalyst.github.io/latency-patterns-in-cpp",
    "The full per-chapter bibliography lives on the site's bibliography page, alongside the results files every number in this deck was read from.",
  ], { fontSize: 18 });
  trackedNotes(s,
    "Two pointers worth leaving on screen at the end: the repo, where every example, test, and results " +
    "file behind this deck lives and runs, and the site, where each pattern gets the full chapter treatment " +
    "this deck only has time to summarize. Enberg's Latency shaped this book's chapter arc and coverage " +
    "decisions, nothing more; every example in this repo is designed from the technique itself, and the " +
    "book's own rule against porting or adapting a reference source held for every chapter, including the " +
    "seven walked through today. The full bibliography, with a citation per chapter, lives on the site, not " +
    "in this deck.");
}

// ============================================================================
if (notesCount !== pageNum) {
  console.error(`ERROR: slide count (${pageNum}) does not match notes count (${notesCount})`);
  process.exit(1);
}

pres.writeFile({ fileName: OUT })
  .then(p => console.log("WROTE", p, "slides:", pageNum, "notes:", notesCount))
  .catch(e => { console.error(e); process.exit(1); });
