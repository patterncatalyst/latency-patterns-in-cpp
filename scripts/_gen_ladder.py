#!/usr/bin/env python3
"""Author the inter-VM IPC latency-ladder figure (paired SVG + excalidraw).

One-off generator for assets/diagrams/inter-vm-ipc-ladder.{svg,excalidraw}.
Bars are log-scaled by the measured round-trip p50 so the three-orders-of-
magnitude gap reads at a glance. Run from the repo root:
    uv run --no-project --with cairosvg python -I scripts/_gen_ladder.py
"""
import math
import sys
from pathlib import Path

SKILL = Path.home() / ".claude/skills/lgtm-diagram-generator/scripts"
sys.path.insert(0, str(SKILL))
import generate_diagram as gd  # noqa: E402

gd.OUT = str(Path(__file__).resolve().parent.parent / "assets" / "diagrams")

# Measured round-trip p50 (microseconds), from examples/12/results/*.txt.
BAR_X = 250
BAR_BASE = 60
BAR_SPAN = 840  # longest bar (virtio-fs) gets BAR_BASE + BAR_SPAN
SCALE = BAR_SPAN / (math.log10(3380) + 1)


def bar_w(us):
    return BAR_BASE + (math.log10(us) + 1) * SCALE


rungs = [
    ("ivshmem", "shared memory ring", 0.57, "0.57 us", "accent", 100),
    ("virtio-vsock", "socket via the kernel", 163.0, "163 us", "user", 220),
    ("virtio-fs", "shared file, 2 virtiofsd hops", 3380.0, "3,380 us (3.4 ms)", "kernel", 340),
]

nodes = []
notes = [
    {"x": 30, "y": 46, "text": "Inter-VM parcel handoff: round-trip p50 for one 64-byte record",
     "size": 16, "color": "#111111", "bold": True, "anchor": "start"},
    {"x": 30, "y": 66, "text": "log scale (microseconds) - the order and the gaps are the finding, not the exact numbers",
     "size": 11.5, "color": "#888", "anchor": "start"},
]

for name, path, us, lbl, style, y in rungs:
    nodes.append({"x": 30, "y": y, "w": 200, "h": 60, "style": "box", "lines": [name, path]})
    w = bar_w(us)
    nodes.append({"x": BAR_X, "y": y + 12, "w": w, "h": 36, "style": style, "lines": [lbl]})

# Gap annotations in amber, to the right of each bar.
notes += [
    {"x": BAR_X + bar_w(163) + 16, "y": 254, "text": "~287x ivshmem",
     "size": 12.5, "color": "#b8650a", "anchor": "start", "bold": True},
    {"x": BAR_X + bar_w(3380) + 16, "y": 374, "text": "~21x vsock,  ~5900x ivshmem",
     "size": 12.5, "color": "#b8650a", "anchor": "start", "bold": True},
    {"x": 30, "y": 452,
     "text": "Two 2-vCPU KVM guests. VM-shaped, not comparable to bare metal.",
     "size": 11.5, "color": "#888", "anchor": "start"},
]

gd.emit("inter-vm-ipc-ladder", 1480, 490, bands=[], nodes=nodes, edges=[], notes=notes)
print("wrote inter-vm-ipc-ladder.{svg,excalidraw}")
