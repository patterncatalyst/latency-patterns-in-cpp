# Appendix C example: RDMA between KubeVirt VMs on OpenShift Local

This demo proves the one-sided RDMA verbs flow works between two KubeVirt
virtual machines on a single-node OpenShift Local (CRC) cluster, over software
RoCE (`rxe`). It is a **correctness** demo, not a performance one: `rxe` runs the
RDMA verbs in the guest kernel, so no latency is reported. Real RDMA needs an
RDMA NIC and a lossless fabric (the appendix covers that production path); CRC is
single-node, so live migration and HA do not apply.

## What it stands up

1. OpenShift Local (CRC) with nested virtualization.
2. The OpenShift Virtualization operator and a HyperConverged resource, which
   deploy KubeVirt.
3. Two KubeVirt VMs on the pod network with **bridge binding** (not masquerade),
   so each VM gets a distinct, directly reachable pod IP. Masquerade would put
   both VMs behind NAT at the same address, and VM-to-VM RDMA could not work.
4. A soft-RoCE (`rxe`) device in each VM, plus the same C++23 one-sided RDMA
   write program Appendix B uses, delivered through cloud-init and built in each
   VM, which transfers data directly between the two VMs.

## Prerequisites

- OpenShift Local (CRC) installed, configured, and set up, with nested
  virtualization enabled. Size it before the first start, roughly 12 vCPU /
  32 GB / 80 GB disk (`crc config set cpus 12 / memory 32768 / disk-size 80`).
- `crc`, `oc`, and `curl` on your PATH. The demo downloads `virtctl` from the
  cluster on first use.
- A KVM-capable host with enough free RAM for CRC's allocation (around 32 GB).
- No RDMA hardware: each VM installs `rdma-core`, the RDMA development libraries,
  `gcc-c++`, and the `rxe` module through cloud-init, and builds the C++ program
  at boot. Nothing is installed on the host; CRC is itself a VM.

## Run it

The demo reads the kubeadmin password from `crc` at run time and never stores it,
and it downloads `virtctl` from the cluster on first use.

```bash
cd examples/14-openshift-virt-rdma
./demo.sh up      # crc start + install OpenShift Virtualization + HyperConverged
./demo.sh vms     # create two KubeVirt VMs, bring up rxe in each
./demo.sh run     # C++ RDMA write between the two VMs; writes results/
./demo.sh down    # delete the VMs   (./demo.sh down stop  also runs crc stop)
```

`run` builds the C++ program in each VM (via cloud-init), then runs the server on
one VM and the client on the other and prints the server's confirmation,
`RDMA WRITE verified: 4096 bytes matched`: the payload moved from one VM into the
other over RDMA, with the server's CPU uninvolved in the transfer.

CRC is memory-hungry (this instance is sized at 12 vCPU / 32 GB). Run
`./demo.sh down stop` when finished to stop the cluster and free the host RAM.

## Files

| Path | What it is |
|---|---|
| `demo.sh` | Drives crc, oc, and virtctl through up / vms / run / down |
| `manifests/01-virtualization-operator.yaml` | Namespace, OperatorGroup, Subscription for OpenShift Virtualization |
| `manifests/02-hyperconverged.yaml` | The HyperConverged resource that deploys KubeVirt |
| `manifests/vm.yaml.tmpl` | A KubeVirt VM (bridge binding on the pod network); cloud-init installs rdma-core, brings up `rxe`, and builds the C++ RDMA program delivered via `write_files` |
| `../13-rdma-remote-memory/cpp/rdma_write_demo.cpp` | The shared C++23 one-sided RDMA write program; `demo.sh` base64-injects it (and its pattern header) into each VM's cloud-init |

## The production path (not run here)

Real RDMA on OpenShift Virtualization passes an SR-IOV Virtual Function straight
into the VM with `deviceType: vfio-pci` and `isRdma: true`, backed by the SR-IOV
Network Operator, Node Feature Discovery, and a PerformanceProfile, over a
lossless RoCEv2 fabric. That path needs an RDMA NIC and switch QoS this guide
does not have; the appendix describes it in full.
