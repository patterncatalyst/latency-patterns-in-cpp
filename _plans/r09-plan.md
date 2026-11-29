---
name: r09 plan — companion conference decks 101 + 201
layout: plan
---

# r09 plan — companion decks (101 intro + 201 deeper/walkthrough)

The LAST v1 deliverable. Decks only; no chapter, example, or script change.
Built with `lgtm-presentation` (pptxgenjs, Red Hat house style), mirroring the
sibling `cpp-design-patterns/presentation/` layout. Relay checkpoint.

## Approach
A new `presentation/` dir in the repo with `deck-helpers.js` (copied from the
skill, unmodified), `assets/` (copied), `package.json` (pptxgenjs pinned), two
builders `deck-101.js` and `deck-201.js`, a `png/` of the twelve book figures
converted from `assets/diagrams/*.svg`, and `build-notes.md`. Decks REUSE the
shipped book figures (no new diagram scenes) so the deck visuals and the site
stay identical. Every measured number on a slide is copied from a chapter's
`results/*.txt` (same discipline as the chapters); VM numbers (Ch10) stay
labelled VM-shaped and non-comparable.

Rejected: authoring new deck-only diagrams (would diverge from the site figures
for no gain); a single combined deck (the 101/201 split is the frozen plan);
a DOCX companion (not in scope for r09; python-docx/cairosvg absent).

## Host-id scrub (public repo)
`newDeck()` hardcodes `pres.author = "Robert Sedor"` and a stale `pres.title`.
Both get overridden in each builder: `pres.author`/`pres.company =
"Pattern Catalyst"`, `pres.title` = the deck's real title. No owner name, home
path, or machine id in any tracked deck source or in the pptx metadata. The
`.pptx` is a zip (binary) so `validate.py` skips it; the scrub is enforced by
setting the metadata explicitly, not by the gate.

## Toolchain
- node present; `npm install pptxgenjs` into `presentation/node_modules`
  (gitignored). Build: `export NODE_PATH=... ; node deck-101.js && node deck-201.js`.
- SVG→PNG: `uv run --no-project --with cairosvg python <skill>/svg_to_png.py`
  (keeps arrow glyphs); fallback `soffice --headless --convert-to png`. Output
  width 1600, into `png/`.
- QA: `soffice --convert-to pdf` + `pdftoppm` to eyeball changed slides.

## Deck 101 — "Latency as a distribution, measured" (~22 slides, intro)
Audience: any engineer. Arc: the average lies -> measure the distribution on a
physical spine metric -> tour the catalog by budget phase, one headline number
each -> the discipline that ties it together.
1. Cover (custom, "LATENCY: A PRACTICAL GUIDE IN C++", 101 subtitle).
2. The average is the number that hides the problem (fig mean-versus-tail).
3. A concrete line: parcel sortation; the belt never waits (fig scan-to-divert-line).
4. The spine metric: scan-to-divert = sense/decide/act; deadline = distance / belt speed.
5. Measure the distribution: p50/p99/p99.9 + histogram; never a mean.
6. Coordinated omission: why the belt makes it physical, and the correction.
7. The budget is physical: Little's Law (in-flight), Amdahl (ceiling); modelling, not a speedup (fig budget-decomposition).
8. Divider: the catalog — one pattern per budget phase.
9. Eliminate work: precompute + O(1); ~5.1x p50, ~14.2x p99.9 (fig eliminating-work-before-after).
10. Lay out data for the cache: AoS->SoA, kill false sharing; ~1.9x / ~3.7x (fig zero-copy-layout-and-false-sharing).
11. The hand-off: wait-free SPSC vs mutex; ~15.3x median (fig wait-free-spsc-handoff).
12. Exploit concurrency: data vs task; ~10x throughput, clears every deadline (fig exploiting-concurrency-fanout).
13. Cache the slow lookup: LRU/LFU/FIFO/SIEVE; SIEVE ~35x vs uncached (fig caching-cache-and-sieve).
14. Shard per core: partition by hash, handle skew; ~8.3x throughput (fig shard-per-core-and-skew).
15. Move it off the path: async + io_uring + backpressure; ~456x p50 (fig async-processing-offpath-handoff).
16. Tame the host: isolcpus/RT/mlock; VM-only, non-comparable (fig taming-the-host-jitter).
17. The catalog as a map: each pattern -> its budget phase (fig pattern-catalog-budget-map).
18. When a pattern is the wrong reach (one line each).
19. The discipline: measure the distribution, label the machine, verify the effect.
20. Where Rust earns a lane (Ch5/6/9: ownership changes the design).
21. Recap / takeaways.
22. References + where to read the guide (links; QR if assets allow).

## Deck 201 — "The patterns, measured" (~26 slides, deeper/walkthrough)
Audience: practitioners. Arc: each representative pattern as problem -> approach
-> real code -> measured distribution -> trade-off. Code slides use real snippets
from `examples/`; tables use real `results/` numbers.
1. Cover (201 subtitle).
2. Recap: the spine + the measurement discipline.
3. The running example in code: LineSimulator + LatencyRecorder (code slide).
4. Divider: Eliminating work -> 5-6 before/after code + distribution table.
7. Divider: Wait-free sync -> 8-9 SPSC ring code (ordering) + table + Rust lane.
10. Divider: Exploiting concurrency -> 11-12 data/task split + throughput table.
13. Divider: Caching -> 14-15 SIEVE hand code + hit-ratio/latency table.
16. Divider: Shard-per-core -> 17-18 routing + skew mitigation + table.
19. Divider: Async processing -> 20-21 off-path ring + event loop + 456x table + backpressure + Rust async lane.
22. Divider: Taming the host -> 23-24 tuning wrappers + VM caveat + cyclictest before/after.
25. The catalog as a decision tool (fig pattern-catalog-budget-map).
26. References + QR.

## Steps
1. Scaffold `presentation/` (helpers, assets, package.json, .gitignore node_modules).
2. Convert the 12 figures to `png/` (1600px).
3. Build `deck-101.js` to the inventory; build + QA (pdf render, eyeball).
4. Build `deck-201.js` to the inventory; build + QA.
5. Opus brand/consistency + claims pass: every number traced to results; notes
   on every slide (notesCount == slideCount); logo on every content slide; no
   em-dash / ban-tier in slide or notes text; no owner name in metadata.
6. `build-notes.md`; commit; ship r09 via lgtm-github (gated push).

## Acceptance criteria
- Two `.pptx` open clean in LibreOffice; 16:9; Red Hat fonts; logo on every
  content slide; custom cover on each.
- Speaker notes on EVERY slide (notesCount == slideCount for both).
- Every measured number on a slide matches a chapter's `results/*.txt`; Ch10
  numbers labelled VM-shaped; no mean reported as a latency.
- Figures are the shipped book SVGs (12 reused), centered, right-stack.
- No slide-visible chapter numbers; ideas named, not "Chapter N".
- `pres.author`/`company` carry no owner name; title is correct per deck.
- Voice: 0 ban-tier over slide + notes text (run scan on extracted text).
- `build-notes.md` documents the rebuild; `node_modules` gitignored.

## Risks
- SVG->PNG glyph drop -> use svg_to_png.py (uv+cairosvg) first, eyeball arrows.
- Number drift on slides -> fill each from results/*.txt, Opus claims pass.
- Owner-name leak in pptx metadata -> explicit author/company override + grep
  the built pptx's docProps/core.xml for the name before shipping.
- notesCount mismatch -> assert in each builder, fail the build if unequal.
