---
title: "Bibliography"
layout: plan
permalink: /bibliography/
description: "The full list of works cited across this guide: the reference works its coverage and rigor draw on, and the published sources of the few algorithms its examples implement from scratch."
---

This is the full list of works cited across the guide, gathered from each
chapter's "For deeper coverage" section. Most are reference works: the guide's
chapter arc, coverage, and rigor draw on them, and no text or code is reproduced
from any of them. A few are the published sources of an algorithm a chapter
implements from scratch, the SIEVE and O(1) LFU eviction policies and the
coordinated-omission correction in the harness; those are named as sources in
the table and credited again where the code uses them. Every example here is
designed from the technique and measured on its own running domain, a parcel
sortation line, in original C++23 (and, in three chapters, Rust).

An "n/a" marks a field the citing chapter does not give: an undated talk, a
living document or project site with no fixed year, or a talk with no named
host.

## Reference books

| Title | Author(s) | Publisher | Year | Used for |
|---|---|---|---|---|
| [*Latency: Reduce Delay in Software Systems*](https://www.manning.com/books/latency) | Pekka Enberg | Manning | 2025 | The guide's reference work for chapter arc and technique coverage, regrouped here into one pattern per chapter, measured on a single host |
| [*Introduction to Algorithms*, 3rd ed.](https://mitpress.mit.edu/9780262033848/introduction-to-algorithms/) | Thomas H. Cormen, Charles E. Leiserson, Ronald L. Rivest, Clifford Stein | MIT Press | 2009 | Eliminating work: the average-case analysis behind a hash table's O(1) lookup, and the constant it hides against a direct array index |
| [*Programming Pearls*, 2nd ed.](https://www.informit.com/store/programming-pearls-9780201657883) | Jon Bentley | Addison-Wesley | 2000 | Eliminating work: trading space for time with a precomputed table |
| [*Operating Systems: Three Easy Pieces*](https://pages.cs.wisc.edu/~remzi/OSTEP/) | Remzi H. Arpaci-Dusseau, Andrea C. Arpaci-Dusseau | Arpaci-Dusseau Books (ostep.org) | 2018 | Eliminating work: demand paging, and why a page's first touch is where its cost lands |
| [*The Art of Multiprocessor Programming*, 2nd ed.](https://shop.elsevier.com/books/the-art-of-multiprocessor-programming/herlihy/978-0-12-415950-1) | Maurice Herlihy, Nir Shavit, Victor Luchangco, Michael Spear | Morgan Kaufmann | n/a | Wait-free synchronization, exploiting concurrency, shard-per-core: wait-free/lock-free progress definitions, data and task parallelism, and partitioned lock-free designs |
| [*Rust Atomics and Locks*](https://marabos.nl/atomics/) | Mara Bos | O'Reilly | 2023 | Wait-free synchronization and exploiting concurrency: acquire/release ordering, `UnsafeCell`-based concurrent structures, and `std::thread::scope` |
| [*Designing Data-Intensive Applications*](https://www.oreilly.com/library/view/designing-data-intensive-applications/9781491903063/) | Martin Kleppmann | O'Reilly | 2017 | Caching and shard-per-core: caching, staleness, and materialized views, plus horizontal/vertical partitioning, request routing, and rebalancing across more than one node; reference for both chapters' cross-node v2 backlog |

## Papers and algorithm sources

| Title | Author(s) | Venue | Year | Used for |
|---|---|---|---|---|
| ["SIEVE is Simpler than LRU: an Efficient Turn-Key Eviction Algorithm for Web Caches"](https://www.usenix.org/conference/nsdi24/presentation/zhang-yazhuo) | Yazhuo Zhang, Juncheng Yang, Yao Yue, Ymir Vigfusson, K. V. Rashmi | USENIX NSDI | 2024 | Source of the SIEVE eviction algorithm implemented in the caching chapter |
| ["An O(1) algorithm for implementing the LFU cache eviction scheme"](http://dhruvbird.com/lfu.pdf) | K. Shah, A. Mitra, D. Matani | self-published | 2010 | Source of the constant-time frequency-bucket LFU structure implemented in the caching chapter |
| ["A Proof for the Queuing Formula: L = λW"](https://doi.org/10.1287/opre.9.3.383) | John D. C. Little | Operations Research | 1961 | The latency budget: the original proof behind Little's Law, applied in the budget model |
| ["Validity of the Single Processor Approach to Achieving Large Scale Computing Capabilities"](https://doi.org/10.1145/1465482.1465560) | Gene Amdahl | AFIPS | 1967 | The latency budget: the original paper behind Amdahl's Law, applied to the parallel-speedup ceiling |
| ["What Every Programmer Should Know About Memory"](https://www.akkadia.org/drepper/cpumemory.pdf) | Ulrich Drepper | Red Hat | 2007 | Zero-copy data layout: the cache-line and false-sharing mechanics the chapter measures directly |

## Talks

| Title | Speaker | Host | Year | Used for |
|---|---|---|---|---|
| ["How NOT to Measure Latency"](https://www.infoq.com/presentations/latency-response-time/) | Gil Tene | Azul Systems | n/a | Source of the coordinated-omission correction `measure::LatencyRecorder` implements (running example and harness; latency as a distribution) |
| ["Machine Architecture: Things Your Programming Language Never Told You"](https://www.youtube.com/watch?v=L7zSU9HI-6I) | Herb Sutter | n/a | 2007 | Zero-copy data layout: array-of-structs versus struct-of-arrays, and why the gap grows with the struct's width |

## Tools, specifications, and project documentation

| Work | Author(s) | Where | Year | Used for |
|---|---|---|---|---|
| [HdrHistogram](https://hdrhistogram.org/) | Gil Tene | hdrhistogram.org | n/a | Latency as a distribution: a production-grade histogram that implements the same backfill idea the guide's minimal `LatencyRecorder` does |
| ["Efficient IO with io_uring"](https://kernel.dk/io_uring.pdf) | Jens Axboe | kernel.dk | n/a | Asynchronous processing: the `io_uring` design document, from the engineer who built it into the Linux kernel |
| ["Asynchronous Programming in Rust"](https://rust-lang.github.io/async-book/) (the async book) | The Rust Project | rust-lang.github.io/async-book | n/a | Asynchronous processing: the executor and reactor model the chapter's Rust lane builds on |
| ["No-op Scheduling-Clock Interrupts"](https://www.kernel.org/doc/html/latest/timers/no_hz.html) (`nohz_full`) | Linux kernel documentation | kernel.org | n/a | Taming the host: what isolating a CPU's timer tick removes, and what it cannot remove on its own |
| [cyclictest](https://wiki.linuxfoundation.org/realtime/documentation/howto/tools/cyclictest/start) | Linux Foundation Real-Time project | wiki.linuxfoundation.org | n/a | Taming the host: the wakeup-latency tool and the before/after methodology the guest-boot comparison follows |
| ["ivshmem-spec"](https://www.qemu.org/docs/master/specs/ivshmem-spec.html) | QEMU project | qemu.org | n/a | Appendix A, sharing memory between virtual machines: the ivshmem-plain device specification the shared-memory lane implements against |
| [virtio-fs](https://virtio-fs.gitlab.io/) | virtio-fs project | virtio-fs.gitlab.io | n/a | Appendix A, sharing memory between virtual machines: the shared-filesystem transport the virtio-fs lane measures |
| [`vsock(7)`](https://man7.org/linux/man-pages/man7/vsock.7.html) | Linux kernel documentation | man7.org | n/a | Appendix A, sharing memory between virtual machines: the `AF_VSOCK` address family the vsock lane connects over |
| ["libibverbs" man pages](https://github.com/linux-rdma/rdma-core) (`ibv_reg_mr(3)`, `ibv_post_send(3)`) | rdma-core project | github.com/linux-rdma/rdma-core | n/a | Appendix B, remote memory across hosts: the verbs calls the one-sided RDMA write and the soft-RoCE demo both build on |
| [RoCEv2](https://www.infinibandta.org/) (Annex A17 to the InfiniBand Architecture Specification) | InfiniBand Trade Association | infinibandta.org | n/a | Appendix B, remote memory across hosts: the Ethernet encapsulation of RDMA verbs named as the common transport |
| [RFC 7609, "Shared Memory Communications over RDMA (SMC-R) Protocol"](https://datatracker.ietf.org/doc/html/rfc7609) | IETF | datatracker.ietf.org | n/a | Appendix B, remote memory across hosts: the socket-transparent RDMA protocol named as the highest software tier |
| [libfabric](https://ofiwg.github.io/libfabric/) (OpenFabrics Interfaces) | OpenFabrics Interfaces Working Group | ofiwg.github.io/libfabric | n/a | Appendix B, remote memory across hosts: the portable, multi-transport verbs abstraction named as a mid-level software tier |
| [UCX](https://openucx.org/) (Unified Communication X) | openucx.org project | openucx.org | n/a | Appendix B, remote memory across hosts: the portable communication framework named alongside libfabric as a mid-level tier |
| [IEEE 802.1Qbb and 802.1Qaz](https://1.ieee802.org/) (Priority-based Flow Control; Enhanced Transmission Selection) | IEEE 802.1 Working Group | ieee802.org/1 | n/a | Appendix B, remote memory across hosts: the lossless-fabric and bandwidth-guarantee standards named as required for a real RoCEv2 deployment |
| [OpenShift Virtualization / KubeVirt documentation](https://kubevirt.io/) | KubeVirt project | kubevirt.io | n/a | Appendix C, the RDMA architecture on OpenShift Virtualization: the `HyperConverged` resource and VM networking bindings the runnable KubeVirt soft-RoCE path deploys |
| [OpenShift SR-IOV Network Operator documentation](https://docs.redhat.com/en/documentation/openshift_container_platform) | Red Hat | docs.redhat.com | n/a | Appendix C, the RDMA architecture on OpenShift Virtualization: the `SriovNetworkNodePolicy` and `SriovNetwork` objects named in the production SR-IOV path |
| [Node Feature Discovery documentation](https://kubernetes-sigs.github.io/node-feature-discovery/) | Red Hat / Kubernetes SIGs | kubernetes-sigs.github.io | n/a | Appendix C, the RDMA architecture on OpenShift Virtualization: the node labeling the production SR-IOV path relies on to target RDMA-capable workers |
| [Node Tuning Operator / PerformanceProfile documentation](https://docs.redhat.com/en/documentation/openshift_container_platform) | Red Hat | docs.redhat.com | n/a | Appendix C, the RDMA architecture on OpenShift Virtualization: the HugePages, CPU isolation, and IOMMU kernel arguments a passthrough Virtual Function needs on its worker node |
