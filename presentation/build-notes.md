# Companion decks - build notes

Two Red Hat-branded 16:9 decks, built with pptxgenjs in the lgtm-presentation
house style. They are the companion conference decks for "Latency: A Practical
Guide in C++".

| Deck source | Output | Slides |
|---|---|---|
| `deck-101.js` | `latency-patterns-101-measuring-latency.pptx` | 22 |
| `deck-201.js` | `latency-patterns-201-the-patterns-measured.pptx` | 26 |
| `deck-appendix-a-inter-vm-ipc.js` | `latency-patterns-appendix-a-inter-vm-ipc.pptx` | 10 |
| `deck-appendix-c-openshift-virt-rdma.js` | `latency-patterns-appendix-c-openshift-virt-rdma.pptx` | 10 |

- **101 - Measuring Latency as a Distribution** (intro, any engineer): the
  average hides the problem, measure the distribution on the physical
  scan-to-divert spine, then tour the pattern catalog by budget phase with one
  headline number each.
- **201 - The Patterns, Measured** (practitioners): each representative pattern
  as problem, a real code excerpt, a measured-distribution table, and the
  trade-off, plus the Rust lanes and the catalog as a decision tool.
- **Appendix A - Sharing Memory Between Virtual Machines** (companion demo deck):
  diagram-led, built to run alongside the `examples/12-inter-vm-ipc` demo. The
  three transports, the shared-memory ring, the measured latency ladder, and the
  run-it-yourself steps. Speaker runbook in `demo-walkthrough-appendix-a.md`.
- **Appendix C - RDMA on OpenShift Virtualization** (companion demo deck):
  diagram-led, built to run alongside the `examples/14-openshift-virt-rdma` demo.
  One-sided RDMA recap, the bridge-vs-masquerade decision, the bring-up stack, the
  soft-RoCE proof, Figure C.1's two paths, and the SR-IOV production path. Speaker
  runbook in `demo-walkthrough-appendix-c.md`.

## Rebuild

```sh
cd presentation
npm install                     # first time only (node_modules is gitignored)

# regenerate figure PNGs from the shipped site diagrams:
for f in ../assets/diagrams/*.svg; do
  uv run --no-project --quiet --with cairosvg python \
    ~/.claude/skills/lgtm-diagram-generator/scripts/svg_to_png.py \
    "$f" "png/$(basename "${f%.svg}").png" 1600
done

node deck-101.js && node deck-201.js
```

Each builder prints `slides: N notes: N` and exits non-zero if the two differ, so
every slide is guaranteed a speaker note on every build.

## Conventions held

- Figures in `png/` are the twelve shipped book diagrams
  (`../assets/diagrams/*.svg`), so the decks and the site stay identical.
- Every measured number is copied from a chapter's `results/*.txt`; the taming
  numbers are labelled VM-shaped and non-comparable to bare metal.
- Red Hat fonts, logo on every content slide, custom cover, speaker notes on
  every slide. Ideas are named, never referenced by chapter number.
- `pres.author` / `pres.company` are set to "Pattern Catalyst": the public repo
  carries no owner name in the pptx metadata.

## QA

```sh
soffice --headless --convert-to pdf --outdir qa latency-patterns-101-measuring-latency.pptx
pdftoppm -jpeg -r 100 -f 1 -l 1 qa/latency-patterns-101-measuring-latency.pdf qa/pg
```

Eyeball changed slides: table first columns do not wrap, code captions sit below
the dark box, figures are centered, the logo is bottom-right on every slide.
