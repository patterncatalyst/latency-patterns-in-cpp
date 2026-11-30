// deck-appendix-c-openshift-virt-rdma.js - "Latency: A Practical Guide in C++"
// Companion demo deck for Appendix C: the RDMA architecture on OpenShift
// Virtualization. Diagram-led, a few slides, built to run alongside the
// examples/14 demo. Red Hat-branded 16:9.
// Build:  node deck-appendix-c-openshift-virt-rdma.js  (from presentation/)

"use strict";

const H = require("./deck-helpers.js");
const {
  COLOR, FONT, W, ASSETS, PNG,
  newDeck, addFooter, addContentTitle, addBullets,
  addStatusTable, addDiagramSlide, addCodeSlide, addCaption, addNotes,
} = H;

const OUT = "latency-patterns-appendix-c-openshift-virt-rdma.pptx";

const pres = newDeck();
pres.title = "Latency: A Practical Guide in C++ - Appendix C: RDMA on OpenShift Virtualization";
pres.author = "Pattern Catalyst";
pres.company = "Pattern Catalyst";
let pageNum = 0;

function S() {
  const s = pres.addSlide(); pageNum += 1; addFooter(s, pageNum); return s;
}
function diagram(eyebrow, title, png, caption, notes, opts) {
  const s = S();
  addDiagramSlide(s, eyebrow, title, png, caption, opts || {});
  addNotes(s, notes);
  return s;
}

// ===========================================================================
// Slide 1: Cover
// ===========================================================================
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
    { text: "RDMA on OpenShift", options: { breakLine: true } },
    { text: "Virtualization" },
  ], {
    x: 5.95, y: 2.42, w: 6.95, h: 2.00,
    fontFace: FONT.title, fontSize: 40, bold: true, color: COLOR.ink,
    align: "left", valign: "top",
  });
  s.addText("Appendix C, a guided demo - two KubeVirt VMs, soft-RoCE, and the one networking choice that decides it", {
    x: 6.00, y: 4.55, w: 6.70, h: 0.90,
    fontFace: FONT.body, fontSize: 16, italic: true, color: COLOR.caption,
    align: "left", valign: "top",
  });
  try { s.addImage({ path: `${ASSETS}/logo-candidate-2.png`, x: 11.10, y: 6.80, w: 1.55, h: 0.37 }); } catch (e) {}
  addNotes(s, "This is the companion demo deck for Appendix C of Latency: A Practical Guide in C++. The cross-host RDMA appendix proved remote memory access between two hosts; this one takes the same architecture and asks what changes when a platform owns the virtual machines rather than you driving qemu by hand. The platform is OpenShift Virtualization, running on single-node OpenShift Local, which is CRC. The demo stands up two KubeVirt virtual machines, puts a software RoCE device in each, and moves data between them over RDMA. One networking decision, bridge binding instead of masquerade, is the whole difference between two VMs that can address each other and two that cannot. Like the cross-host appendix, this is a correctness proof of the verbs flow and not a latency measurement: software RoCE answers the verbs in the guest kernel, on top of a nested hypervisor, so a number timed here would describe the emulation and nothing else. The production path, a real RDMA NIC sliced into Virtual Functions, is described but needs hardware this lab does not have.");
}

// ===========================================================================
// Slide 2: Recap, one-sided RDMA
// ===========================================================================
diagram(
  "THE ARCHITECTURE",
  "One-sided RDMA, the shape being mapped onto a platform",
  "rdma-one-sided-write",
  "Figure: a one-sided RDMA write. The client writes straight into the server's registered memory by rkey, with the server's CPU uninvolved.",
  "Start with the shape the cross-host appendix established. In a one-sided RDMA write, the client posts a work request that lands directly in the server's pre-registered memory, addressed by a remote key the two exchanged once at setup. The server's CPU is not involved in the transfer; the network adapter places the bytes and raises a completion. That is the property worth carrying onto a platform: the remote side does not spend a cycle per message, which is what makes RDMA interesting for a deadline-bound path in the first place. The question this appendix answers is whether that same flow survives when the two endpoints are KubeVirt virtual machines a cluster schedules, rather than two hosts you wired together yourself. The verbs are identical; what changes is everything around them, the networking most of all.");

// ===========================================================================
// Slide 3: The platform problem
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "THE PLATFORM PROBLEM", "A KubeVirt VM is not a bare KVM guest");
  addBullets(s, [
    "A KubeVirt VM is a workload the platform schedules, networks, and can reschedule on its own terms, not a guest you launch with qemu-system-x86_64.",
    "The pod network was built for a web service behind a load balancer, where a pod rarely needs to address another pod directly.",
    "KubeVirt's default pod binding is masquerade: every VM sits behind a NAT and sees the same internal gateway, so no VM has an address another VM can reach.",
    "RDMA needs two peers that can address each other directly. Masquerade removes exactly that, before a single verbs call runs.",
  ], { fontSize: 16.5 });
  addNotes(s, "The reason this appendix exists is that a KubeVirt virtual machine is not the bare KVM guest the inter-VM appendix drove by hand. It is a workload the platform schedules, connects to a network, and may move, and every one of those platform defaults was designed for a web service, not for two peers that need to reach each other directly. The pod network is the sharpest example. KubeVirt's usual pod binding is masquerade, which puts each VM behind a NAT translation inside its own pod, and every masqueraded VM sees the same internal gateway address no matter where it runs. A masqueraded VM can reach the outside world, but it has no address another VM can dial, because there is no distinct per-VM address to dial in the first place. RDMA begins with the two sides exchanging addresses and remote keys, so a binding that leaves each VM without a reachable address stops the flow before it starts. That is the problem the next slide fixes with one line.");
}

// ===========================================================================
// Slide 4: The one decision
// ===========================================================================
{
  const s = S();
  addCodeSlide(s, "THE ONE DECISION", "Bridge binding, not masquerade", "yaml", [
    "# Masquerade (KubeVirt default): every VM behind one NAT",
    "# address -> no VM can address another -> RDMA cannot start.",
    "",
    "# Bridge binding: the VM's interface joins the pod-network",
    "# bridge, so each VM gets its own distinct, reachable pod IP.",
    "interfaces:",
    "  - name: default",
    "    bridge: {}          # not  masquerade: {}",
    "networks:",
    "  - name: default",
    "    pod: {}",
  ], "One binding choice decides whether VM-to-VM RDMA is possible at all.", { fontSize: 13 });
  addNotes(s, "The fix is a single networking choice on the VM's interface. Instead of masquerade, the VM uses bridge binding, which attaches its interface straight to the pod-network bridge the same way an ordinary pod's interface attaches. With bridge binding, each VM gets its own distinct, directly reachable pod IP, which is the one thing VM-to-VM RDMA needs before anything else. Without a routable address on each side there is no address or remote-key exchange to perform, because there is nothing to exchange. This is the whole networking decision, and it is a common mistake, because masquerade is the default and works fine for the outbound traffic most VMs do. It fails without an error for this use case: the VMs boot, they reach the internet, and they cannot see each other. Everything else in the demo follows once each VM has a reachable address.");
}

// ===========================================================================
// Slide 5: The runnable stack
// ===========================================================================
diagram(
  "WHAT THE DEMO BUILDS",
  "The runnable stack, from CRC down to two VMs",
  "kubevirt-rdma-stack",
  "Figure: the operator and HyperConverged deploy KubeVirt; two bridge-bound VMs each load rxe and trade RDMA over the pod network.",
  "This is what the demo stands up, from the top down. CRC is a single OpenShift node running as your user with nested virtualization on, so the node can itself run virtual machines. The OpenShift Virtualization operator, with a HyperConverged resource, deploys KubeVirt's control plane into the cluster, which is what lets it run VirtualMachine objects alongside pods. Two VMs, roce-a and roce-b, come up from a Fedora image whose cloud-init installs the RDMA user-space libraries and loads the software RoCE kernel module over the VM's own pod-network interface. Because both use bridge binding, each has a distinct pod IP in the cluster's pod range, shown here as the two addresses the proof recorded. An rping between those two addresses is the RDMA write, VM to VM, with no change to the host underneath any of it. The bottom line on the figure is the point to hold: bridge binding gives each VM a reachable IP, and this remains a correctness proof, because software RoCE reports no meaningful latency.");

// ===========================================================================
// Slide 6: The proof
// ===========================================================================
{
  const s = S();
  addCodeSlide(s, "THE PROOF", "What the run records", "text", [
    "# results/kubevirt-roce-proof.txt",
    "crc_openshift_version=4.22.14",
    "openshift_virtualization_version=4.22.16",
    "vm_a_ip=10.217.0.94   vm_b_ip=10.217.0.95",
    "",
    "roce-a: link rxe0/1 state ACTIVE physical_state LINK_UP netdev eth0",
    "roce-b: link rxe0/1 state ACTIVE physical_state LINK_UP netdev eth0",
    "",
    "ping data: rdma-ping-0: ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghi",
    "ping data: rdma-ping-1: BCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghij",
    "ping data: rdma-ping-2: CDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijk",
  ], "Correctness: two distinct VM IPs, rxe ACTIVE in each, and data moving VM to VM over RDMA. No latency claimed.", { fontSize: 12 });
  addNotes(s, "The proof file records three things, and together they are the claim. First, the versions and the two VM IPs: distinct addresses in the cluster's pod range, which is bridge binding doing its job. Second, each VM reports its software RoCE device in the ACTIVE state over eth0, its pod-network interface, which is what lets any verbs call run at all. Third, the rping payloads: each ping-data line is a buffer that made a full round trip over RDMA between two separate virtual machines, not two processes sharing one guest, and the shifting-alphabet pattern is rping's own check that the bytes returned match the bytes sent. What the run does not record is a latency number. Software RoCE answers every verbs call on an ordinary vCPU inside the guest kernel, layered on a nested hypervisor, so any time measured here would be the emulation's overhead, two caveats deep, and presenting it as an RDMA figure would repeat the mistake the cross-host appendix warned against. The run proves the flow works on the platform, and stops there.");
}

// ===========================================================================
// Slide 7: Two paths (Figure C.1)
// ===========================================================================
diagram(
  "TWO PATHS",
  "Bridge today, a Virtual Function in production",
  "openshift-virt-rdma",
  "Figure C.1: the runnable soft-RoCE path shares the pod network with bridge binding; the production path passes an SR-IOV Virtual Function straight into the guest kernel.",
  "The runnable path is on the left, and it is the one the demo stands up: both VMs share the pod network through bridge binding, each loads a software RoCE device, and rping runs between their two IPs. The production path is on the right, and it changes the shape of the problem, because the pod network leaves the picture entirely. Instead of a VM's interface attaching to a bridge, a slice of a physical RDMA NIC, a Virtual Function, is handed straight to the guest kernel's own driver, bypassing the pod network and the software emulation both. That path needs a real RDMA NIC and a cluster built to carve and hand out Virtual Functions, which a single CRC node does not have, so it is drawn here as described-not-built. The value of putting them side by side is the migration story: the left path is how you prove the architecture and the manifests on hardware you already have, and the right path is the same architecture once a real NIC and a lossless fabric are under it.");

// ===========================================================================
// Slide 8: The production path
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "THE PRODUCTION PATH", "Three operators, and the marker that routes a VF to a VM");
  addStatusTable(s, [
    { code: "SR-IOV Operator", name: "carves the NIC", purpose: "Discovers SR-IOV-capable NICs, splits each into Virtual Functions, binds the RDMA ones to vfio-pci, and creates the attachments a VM's interface references." },
    { code: "Node Feature Disc.", name: "labels nodes", purpose: "Tags each node with what its hardware offers (rdma.capable, network-sriov.capable) so the operator and scheduler know which nodes qualify." },
    { code: "Node Tuning Op.", name: "PerformanceProfile", purpose: "Reserves HugePages, isolates CPUs, and sets the IOMMU kernel arguments a passthrough device needs to map safely into a guest." },
    { code: "isRdma: true", name: "the VF marker", purpose: "On an SriovNetworkNodePolicy, sends the whole Virtual Function to the guest kernel's own driver, not a container CNI. The fabric still needs RoCEv2 PFC/ETS." },
  ], { colW: [2.75, 2.35, 6.99], rowH: 1.02, y: 1.85, h: 4.35 });
  addNotes(s, "The production path is named in full even though it does not run here, because it is what the runnable demo is a rehearsal for. Three operators carry the platform side. The SR-IOV Network Operator discovers which NICs support SR-IOV, carves each into Virtual Functions, binds the ones meant for RDMA to vfio-pci, and creates the network attachments a VM references. Node Feature Discovery labels each node with what its hardware offers, so the operator and the scheduler both know which nodes are candidates before anything lands on them. The Node Tuning Operator, through a PerformanceProfile, reserves HugePages, isolates CPUs, and sets the IOMMU kernel arguments a passthrough device needs. The marker that ties it together is isRdma true on the node policy: it sends the entire Virtual Function, register set and all, to the guest kernel's own driver, the same way a bare-metal Virtual Function reached a KVM guest in the cross-host appendix, rather than through a container RDMA plugin. One caveat belongs here: the operator carves the VF and tags the link, but the Ethernet fabric still needs the same lossless PFC and ETS configuration RDMA always needs, and the application in the VM still marks its own traffic's priority.");
}

// ===========================================================================
// Slide 9: Run it yourself
// ===========================================================================
{
  const s = S();
  addCodeSlide(s, "RUN IT YOURSELF", "Four subcommands, mostly waiting", "bash", [
    "cd examples/14-openshift-virt-rdma",
    "",
    "# 1. crc start, install OpenShift Virtualization, deploy HyperConverged",
    "./demo.sh up",
    "",
    "# 2. create roce-a and roce-b (bridge binding), bring up rxe in each",
    "./demo.sh vms",
    "",
    "# 3. rping between the two VMs; writes results/",
    "./demo.sh run",
    "",
    "# 4. read the proof (versions, rxe ACTIVE, ping data)",
    "cat results/kubevirt-roce-proof.txt",
    "",
    "./demo.sh down stop   # delete VMs and stop crc, freeing ~32 GB",
  ], "The kubeadmin password is read from crc at run time, never stored. Full walkthrough in Appendix C.", { fontSize: 12 });
  addNotes(s, "The demo is one script with four subcommands, and the appendix walks each one with the output to expect. Up starts CRC if needed, waits for the operator catalog to reconnect after the cold start, installs OpenShift Virtualization, and brings up KubeVirt through a HyperConverged resource; this is the long step. Vms creates the two bridge-bound VMs, waits for both to run, and waits for each VM's cloud-init to finish loading software RoCE. Run starts an rping server on one VM and a client on the other and writes the exchange into results. Reading the proof file shows the two distinct IPs, the active RoCE device in each VM, and the payloads that crossed between them. A few operational notes matter: CRC is memory-hungry, so size it at roughly twelve vCPU and thirty-two gigabytes before the first start, and run down stop when finished, because a running cluster holds that memory whether or not the demo is using it. The script reads the kubeadmin password from CRC at run time and never stores or prints it, downloads virtctl from the cluster on first use, and changes nothing on the host, since CRC is itself a virtual machine.");
}

// ===========================================================================
// Slide 10: References and caveats
// ===========================================================================
{
  const s = S();
  addContentTitle(s, "FOR DEEPER COVERAGE", "Caveats and where to run it");
  addBullets(s, [
    "A VM holding a vfio-pci SR-IOV device cannot live-migrate on its own; single-node OpenShift Local has no live migration to give up regardless.",
    "Red Hat supports RoCEv2 for RDMA on OpenShift; InfiniBand is generally not on the standard SR-IOV Network Operator path.",
    "OpenShift Virtualization / KubeVirt docs (kubevirt.io); SR-IOV Network Operator, Node Feature Discovery, and Node Tuning Operator docs.",
    "The guide: github.com/patterncatalyst/latency-patterns-in-cpp and patterncatalyst.github.io/latency-patterns-in-cpp",
  ], { fontSize: 15.5 });
  addNotes(s, "Two caveats close the architecture out. A VM holding a passthrough Virtual Function cannot live-migrate on its own, because the passthrough binds it to the physical NIC on its current node; migrating it needs a bond that fails the VM over to a paravirtual leg while the passthrough leg is rebuilt elsewhere. Single-node OpenShift Local sidesteps the whole question, since with one node there is no live migration, no high availability, and no eviction to lose in the first place, which is the same limit the bridge-networked demo already lives under. On the fabric, Red Hat supports RoCEv2 for RDMA on OpenShift, and InfiniBand is generally not on the standard SR-IOV Network Operator path, which narrows the realistic choice to the same RoCEv2-over-Ethernet transport the cross-host appendix favored. The platform documentation for KubeVirt and for the three operators is where the production path is spelled out in full, and the repository and site carry the runnable demo, the manifests, and the recorded proof for anyone who wants to stand it up on their own cluster.");
}

// ===========================================================================
pres.writeFile({ fileName: OUT })
  .then(p => {
    const slideCount = pageNum;
    let notesCount = 0;
    for (const sl of pres.slides) {
      if (sl._slideObjects && sl._slideObjects.some(o => o._type === "notes")) notesCount += 1;
    }
    console.log("WROTE", p, "slides:", slideCount, "notes:", notesCount);
    if (notesCount !== slideCount) {
      console.error("MISMATCH: slides", slideCount, "notes", notesCount);
      process.exit(1);
    }
  })
  .catch(e => { console.error(e); process.exit(1); });
