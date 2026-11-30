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
4. A soft-RoCE (`rxe`) device in each VM, over which `rping` transfers data
   directly between the two VMs.

## Run it

Needs `crc` (configured and set up, with nested virt), `oc`, and `curl`. The demo
reads the kubeadmin password from `crc` at run time and never stores it, and it
downloads `virtctl` from the cluster on first use.

```bash
cd examples/14-openshift-virt-rdma
./demo.sh up      # crc start + install OpenShift Virtualization + HyperConverged
./demo.sh vms     # create two KubeVirt VMs, bring up rxe in each
./demo.sh run     # rping between the two VMs; writes results/
./demo.sh down    # delete the VMs   (./demo.sh down stop  also runs crc stop)
```

`run` prints the `ping data: rdma-ping-N: ...` lines, which is the payload moving
from one VM into the other over RDMA.

CRC is memory-hungry (this instance is sized at 12 vCPU / 32 GB). Run
`./demo.sh down stop` when finished to stop the cluster and free the host RAM.

## Files

| Path | What it is |
|---|---|
| `demo.sh` | Drives crc, oc, and virtctl through up / vms / run / down |
| `manifests/01-virtualization-operator.yaml` | Namespace, OperatorGroup, Subscription for OpenShift Virtualization |
| `manifests/02-hyperconverged.yaml` | The HyperConverged resource that deploys KubeVirt |
| `manifests/vm.yaml.tmpl` | A KubeVirt VM (bridge binding on the pod network) with cloud-init that installs rdma-core and brings up `rxe` |

## The production path (not run here)

Real RDMA on OpenShift Virtualization passes an SR-IOV Virtual Function straight
into the VM with `deviceType: vfio-pci` and `isRdma: true`, backed by the SR-IOV
Network Operator, Node Feature Discovery, and a PerformanceProfile, over a
lossless RoCEv2 fabric. That path needs an RDMA NIC and switch QoS this guide
does not have; the appendix describes it in full.
