---
title: "r13 plan: Appendix A guided demo + companion deck"
layout: plan
output: false
---

# r13 — Appendix A (inter-VM IPC): guided demo + companion deck

## Approach

Turn Appendix A (inter-VM IPC, `examples/12`) into a hands-on, follow-along
demo and give it a companion slide deck, the way the quantum book shipped a
guided demo (its Appendix D) plus a deck and a speaker runbook. The guided
demo lives **in the existing Appendix A page** as a new "Exercise it
yourself" section (user decision 2026-11-30), not as a new appendix letter.
Appendix C (KubeVirt RDMA) gets the same treatment separately as r14.

Rejected: a new "Appendix D: guided demo" page (would split related material
across the appendix list); README-only (the guided demo should be a
first-class site section).

## Steps

1. **Guided-demo section** in `_docs/12-appendix-inter-vm-ipc.md` — a new
   `## Exercise it yourself` section placed after "Build, run, observe".
   Numbered steps, each with the exact command, the real expected output
   (drawn from the measured `results/` files, not invented), and a short
   "what you are looking at" note:
   - Before you start (host prereqs: `/dev/kvm`, `/dev/vhost-vsock`,
     `/dev/shm` usable unprivileged; the pinned toolchain; clone).
   - Step 1 — build the static benchmark (`./demo.sh build`).
   - Step 2 — provision the two-guest pair (`./demo.sh provision`).
   - Step 3 — run the three lanes (`./demo.sh run`), read the ladder.
   - Step 4 — read the `results/` files and the histograms.
   - Step 5 — the in-process ring test (`ctest --preset default -R ShmRing`),
     no VM needed.
   - Teardown (`./demo.sh down`).
2. **Companion deck** `presentation/deck-appendix-a-inter-vm-ipc.js` →
   `latency-patterns-appendix-a-inter-vm-ipc-r13.0.pptx`. Mostly diagrams,
   ~10 slides. Reuse Figure A.1 (`inter-vm-ipc-paths`) as a PNG; add one
   latency-ladder figure. Speaker notes on every slide
   (`notesCount == slideCount`). Author/company overridden to "Pattern
   Catalyst" (newDeck hardcodes a personal name — must override for a public
   repo).
3. **Speaker runbook** `presentation/demo-walkthrough-appendix-a.md`
   (pre-flight, arc mapped to the deck, per-step, troubleshooting, a
   one-paragraph fallback).
4. Housekeeping: `_plans/verification-log.md` r13 entry;
   `presentation/build-notes.md` note; `python3 scripts/validate.py` clean;
   `lgtm-professional-voice` scan clean on the new prose.

## Acceptance criteria

- `_docs/12` has a numbered guided-demo section; every command matches
  `examples/12/demo.sh` subcommands; every output figure matches a value in
  `examples/12/results/*.txt` (no invented numbers).
- Deck builds to a `.pptx`; `notesCount == slideCount`; author is "Pattern
  Catalyst", not a personal name; diagrams render centered.
- Speaker runbook exists and maps to the deck.
- `validate.py` passes all three checks; voice scan reports 0 ban-tier on the
  new prose.

## Risks

- Invented output numbers. Detection: cross-check every figure against
  `results/*.txt`.
- Voice ban-tier words slipping into the new prose or notes. Detection:
  run `scan.sh`.
- Host-id leak in the walkthrough (home path, hostname). Detection:
  `validate.py` host-ids check.
