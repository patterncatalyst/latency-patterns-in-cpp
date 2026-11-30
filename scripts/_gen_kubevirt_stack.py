#!/usr/bin/env python3
"""Author the KubeVirt soft-RoCE bring-up stack figure (paired SVG + excalidraw).

One-off generator for assets/diagrams/kubevirt-rdma-stack.{svg,excalidraw}:
the runnable path the Appendix C demo stands up, from the CRC node down to two
bridge-bound VMs trading RDMA over rxe. Run from the repo root:
    uv run --no-project --with cairosvg python -I scripts/_gen_kubevirt_stack.py
"""
import sys
from pathlib import Path

SKILL = Path.home() / ".claude/skills/lgtm-diagram-generator/scripts"
sys.path.insert(0, str(SKILL))
import generate_diagram as gd  # noqa: E402

gd.OUT = str(Path(__file__).resolve().parent.parent / "assets" / "diagrams")

bands = [
    {"x": 40, "y": 70, "w": 1020, "h": 600,
     "label": "OpenShift Local (CRC) node - nested virtualization, runs as your user, host unchanged",
     "fill": "#fafafa"},
]

nodes = [
    {"x": 90, "y": 110, "w": 920, "h": 72, "style": "user",
     "lines": ["OpenShift Virtualization operator (CNV)",
               "HyperConverged -> virt-api, virt-controller, virt-handler"]},
    {"x": 110, "y": 250, "w": 380, "h": 180, "style": "box",
     "lines": ["VM: roce-a", "bridge binding on the pod network",
               "pod IP 10.217.0.94", "rxe0 soft-RoCE over eth0"]},
    {"x": 610, "y": 250, "w": 380, "h": 180, "style": "box",
     "lines": ["VM: roce-b", "bridge binding on the pod network",
               "pod IP 10.217.0.95", "rxe0 soft-RoCE over eth0"]},
    {"x": 110, "y": 500, "w": 880, "h": 60, "style": "kernel",
     "lines": ["pod network bridge (10.217.0.0/22) - each VM gets its own reachable IP"]},
]

edges = [
    # VM-to-VM RDMA, the headline path
    {"x1": 490, "y1": 300, "x2": 610, "y2": 300, "bidir": True, "amber": True,
     "label": "rping: RDMA write, VM to VM", "ly": -12},
    # each VM down to the bridge
    {"x1": 300, "y1": 430, "x2": 300, "y2": 500},
    {"x1": 800, "y1": 430, "x2": 800, "y2": 500},
]

notes = [
    {"x": 40, "y": 606, "bold": True, "color": "#111111", "size": 13,
     "text": "Bridge binding gives each VM a distinct, reachable pod IP; masquerade would hide both behind one NAT address."},
    {"x": 40, "y": 628, "color": "#888", "size": 11.5,
     "text": "Correctness proof of the verbs flow only: rxe runs the verbs in the guest kernel, so no latency is reported."},
]

gd.emit("kubevirt-rdma-stack", 1100, 690, bands=bands, nodes=nodes, edges=edges, notes=notes)
print("wrote kubevirt-rdma-stack.{svg,excalidraw}")
