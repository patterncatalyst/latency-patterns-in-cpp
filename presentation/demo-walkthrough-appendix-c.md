# Demo walkthrough: speaker runbook (Appendix C, RDMA on OpenShift Virtualization)

The runbook for presenting the Appendix C demo live, alongside
`latency-patterns-appendix-c-openshift-virt-rdma.pptx`. It maps each slide to
a command, gives the output to expect, and carries a fallback for a cut demo
slot. The reader-facing version, with full expected output, is the "Exercise
it yourself" section of Appendix C on the site.

## Pre-flight (do this well before the session)

CRC and the two VMs take many minutes to come up, so none of `up` or `vms`
is a live-demo step. Before the talk, with CRC already installed and sized
(roughly 12 vCPU / 32 GB, nested virtualization on):

```bash
cd examples/14-openshift-virt-rdma
./demo.sh up     # crc start + operator + HyperConverged (minutes)
./demo.sh vms    # create roce-a and roce-b, bring up rxe (minutes)
./demo.sh run    # confirm the ping-data lines appear, results/ written
```

Leave the VMs running. During the session you re-run only `./demo.sh run`,
which takes seconds, and show `results/kubevirt-roce-proof.txt`. Run
`./demo.sh down stop` after the talk to free the roughly 32 GB CRC holds.

The demo reads the `kubeadmin` password from `crc` at run time and never
stores or prints it, and downloads `virtctl` from the cluster on first use.

## The arc, mapped to the deck

| Slides | Beat | Live action |
|---|---|---|
| 1-2 | The architecture to map | none (recap one-sided RDMA) |
| 3-4 | The platform problem; bridge vs masquerade | none (the one decision) |
| 5 | What the demo builds | show `oc get vmi -n default -o wide` |
| 6 | The proof | `./demo.sh run`, then `cat results/kubevirt-roce-proof.txt` |
| 7-8 | Two paths; the production path | none (architecture) |
| 9-10 | Run it yourself; caveats | show the four subcommands |

## Step 1: Up (pre-flight, slides 1-4)

`./demo.sh up` starts CRC, waits for the operator catalog to reconnect,
installs OpenShift Virtualization, and brings up KubeVirt via a
HyperConverged resource. It ends on `OpenShift Virtualization is ready.`
This is the long step; do it before the audience arrives.

## Step 2: VMs (pre-flight, slide 5)

`./demo.sh vms` creates the two bridge-bound VMs and waits for `rxe` in each.
Keep the closing `oc get vmi` table handy for slide 5: it shows `roce-a` and
`roce-b` each `Running` with a distinct pod IP. Make the point that the two
distinct IPs are bridge binding at work.

## Step 3: Run the RDMA exchange (slide 6)

The one command to run live, seconds against the already-booted VMs:

```bash
./demo.sh run
cat results/kubevirt-roce-proof.txt
```

Point at the server's `RDMA WRITE verified: 4096 bytes matched` line: the
client wrote a known pattern straight into the server's buffer, between two
separate VMs over RDMA, and the server read it back intact. Then show the proof
file's `rxe0 ... state ACTIVE` lines for both VMs. Say clearly that there is no
latency number and why: software RoCE runs the verbs in the guest kernel on a
nested hypervisor, so a time here would describe the emulation, not RDMA
hardware.

## Step 4: The close (slides 7-10, no command)

Slide 7 (Figure C.1) contrasts the runnable bridge path with the production
SR-IOV path. Slide 8 is the three operators and the `isRdma: true` marker.
Slide 10 closes on the caveats: a passthrough VF blocks live migration, and
single-node CRC has none to give up; RoCEv2 is the supported fabric.

## Troubleshooting

- **`up` times out on the catalog or the operator.** A cold CRC start is
  slow and the marketplace reconnects late; re-run `./demo.sh up`, which is
  idempotent and resumes where it left off.
- **A VM never reaches `rxe ready`.** Its cloud-init is still installing
  `rdma-core` or loading the module. Give it another minute; if it persists,
  `./demo.sh down` and `./demo.sh vms` again.
- **`run` shows no verified line.** The server did not come up or the two
  VMs cannot address each other. Confirm both have distinct IPs with
  `oc get vmi -n default -o wide`; a shared or missing IP means the binding
  reverted to masquerade.
- **The host is low on memory.** CRC holds its full allocation while running.
  `./demo.sh down stop` releases it.

## One-paragraph version (if the demo slot is cut)

The cross-host RDMA architecture maps onto OpenShift Virtualization with one
decision that matters: bridge binding, not masquerade, so each KubeVirt VM
gets a distinct, reachable pod IP. With that, two VMs on single-node
OpenShift Local each load a software RoCE device and the same C++ one-sided RDMA program as Appendix B moves data
between them over RDMA, proving the verbs flow works on the platform. It is a
correctness proof, not a benchmark, because software RoCE runs in the guest
kernel. The production path passes a real NIC's SR-IOV Virtual Function
straight into the guest, which needs hardware a single CRC node does not have.
