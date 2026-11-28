# r07 plan — Chapter 11 "Catalog index" + cross-reference cleanup

Content + cleanup only. No VM lab, no new Rust, examples/_lib + examples/common
frozen. Push gated on explicit owner approval. Relay checkpoint.

## Approach
Ship _docs/11-catalog-index.md INDEX-ONLY (no examples/11-*, no results/): a short
framing intro + one pattern-catalog TABLE (ten rows, Ch1-Ch10; Ch0 is the harness,
excluded) + a compact "when a pattern is the wrong reach" prose subsection + one
overview figure (Figure 11.1). No reader-facing verification footer (Ch10 precedent).

Table columns (5): Pattern (linked by NAME via relative_url permalink, never a
number) · Budget line it addresses (sense/decide/act, "whole window", or
"modelling") · Reach for it when (problem signal) · Host/VM · Measured effect
(from each chapter's Measure section / results/*.txt; never a mean; Ch2 =
"modelling, not a speedup"; Ch10 VM-shaped, non-comparable to bare metal).

Rejected: a runnable Ch11 example (would duplicate/invent a technique — scope
violation; outline effect "n/a"); a dedicated one-chapter Part (diverges from
frozen outline); a prose list (violates prefer-tables); no figure (only chapter
without its paired diagram).

Per-chapter-deliverables carve-out (banked): the "each chapter ships an example"
rule targets the technique chapters Ch0-Ch10; Ch11 is their index and its empirical
content is their real results reused in the Measured-effect column.

## Steps
(a) Catalog chapter
1. Author _docs/11-catalog-index.md (order: 11, part: "Scaling and the Host",
   no verification footer).
2. Fill Measured-effect from each chapter's Measure section + examples/0N-*/results.
3. Figure 11.1 paired svg+excalidraw via lgtm-diagram-generator (scan-to-divert
   budget overview: each pattern -> the sense/decide/act phase it targets).

(b) Cross-reference cleanup (COMMENT lines only; examples/ is Jekyll-excluded, so
    source hygiene, zero site impact; NO rebuild/re-measure):
4-10. Rename numbered sibling refs to pattern names in ch01-ch04 comments:
   - 01/cpp/include/ch01/loaded_scan_stage.hpp:29,55 (":55" = the known "Chapter 3")
   - 01/.../sample_collecting_probe.hpp:14,19,33
   - 01/.../src/main.cpp:12,53,55,94
   - 02/.../ch02/budget_model.hpp:10; ch02/pipeline_timing.hpp:16,35
   - 02/.../src/main.cpp:11,54,158; src/stage_workloads.cpp:21
   - 03/.../ch03/resolution_probe.hpp:11,31
   - 04/.../ch04/parcel_ledger_before.hpp:27; ch04/resolution_probe.hpp:29
   Name map: Ch0 -> "the running example"; Ch1 -> "latency as a distribution";
   Ch3 -> "eliminating work". (~21 occurrences, 4 examples.)
   NOT touched (not cross-refs; editing desyncs results/forces re-measure): self-ID
   file banners, README/CMake chapter-N headers, and every emitted
   `out << "# Chapter N ... run:"` line with its matching results/*.txt header.
11. Optional: reword 00-outline.md's "Chapters 5,6,9 ... Chapter 10" sentence to names.

(c) Part-ordering reconcile (DOCS ONLY; shipped front-matter order/part already
    correct, do NOT touch it):
12. 00-outline.md: move the Ch9 row to "Scaling and the Host" to match front-matter.
13. _parts/03-concurrency-and-synchronization.md: drop the async clause.
    _parts/04-scaling-and-the-host.md: add the async chapter + note the catalog closes it.

(d) Site wiring:
14. chapters.html/index.html/part_index: NO edits (auto-generate from front-matter);
    verify Ch11 renders under Scaling, count increments.
15. _example_pages/index.md: do NOT add a Ch11 row; soften intro "Every chapter ...
    ships one runnable example" -> "Every technique chapter ...".
16. diagrams.html: add the Figure 11.1 include after Figure 10.1.
17. bibliography.md: confirm only, no change.
18. _plans/dependency-pins.md: optional "Ch11: index-only, no new deps".

Carried nits: percentile per-call sort STAYS DEFERRED (frozen _lib); CLAUDE.md
voice-scanner false positive — config not in-repo, stays recorded; reader-facing
verification-footer sweep is r08 (Ch11 ships without one).

## Acceptance criteria
- 11-catalog-index.md: order 11, part Scaling and the Host, no verification footer.
- Table exactly ten rows (Ch1-Ch10); every Measured-effect cell matches that
  chapter's Measure/results (Ch2 modelling; Ch10 VM-labelled); no mean as a latency.
- Every pattern links by name; no visible "Chapter N" in the catalog reader content.
- grep -rnEi 'chapter[s]?[ _-]+[0-9]' over examples/*/cpp returns only the kept
  self-ID headers/result-header lines; zero sibling number cross-refs remain.
- 00-outline.md table + both _parts blurbs agree with front-matter (0->11, Ch9 Scaling).
- _example_pages/index.md claims no Ch11 example; diagrams.html has Figure 11.1;
  paired 11-*.svg/.excalidraw exist.
- validate.py all PASS; _lib + common unchanged; voice 0 ban-tier; Jekyll renders Ch11.

## Risks
- Effect-number drift -> fill each cell from results/*.txt, claims-audit at validate.
- Breaking shipped nav/URLs -> touch only docs/blurbs, never shipped front-matter.
- Editing an emitted result-header during the sweep -> comment lines only.
- Over-cross-referencing reintroduced in the catalog -> name-only links, grep-gated.
