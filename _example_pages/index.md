---
title: "Examples"
layout: plan
permalink: /examples/
description: "Every runnable example in this repo, mapped to the chapter it supports."
---

Every technique chapter in this guide ships one runnable example under
[`examples/`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples)
in the repo, measured against the same parcel sortation line, and the first
appendix adds one of its own. This page fills in one row per example as each
chapter lands. See the
[iteration plan]({{ '/plans/iteration-plan/' | relative_url }}) for the order
chapters ship in.

| Example | What it shows | Chapter |
|---|---|---|
| [`00-running-example`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/00-running-example) | The parcel sortation line and the measurement harness; the uncorrected scan-to-divert baseline every later chapter compares against | [The running example and the harness]({{ '/docs/00-running-example-and-harness/' | relative_url }}) |
| [`01-latency-as-a-distribution`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/01-latency-as-a-distribution) | A loaded scan stage (real decode cost plus a periodic stall); the same run measured naively and with coordinated-omission correction, mean shown next to the percentiles | [Latency as a distribution]({{ '/docs/01-latency-as-a-distribution/' | relative_url }}) |
| [`02-latency-budget`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/02-latency-budget) | The per-stage decomposition of scan-to-divert, with Little's Law and Amdahl's Law computed as planning models from the measured run | [The latency budget]({{ '/docs/02-the-latency-budget/' | relative_url }}) |
| [`03-eliminating-work`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/03-eliminating-work) | The scan decode path before and after: per-parcel allocation, a hash-map lookup, and a rebuild replaced by a precomputed divert table with O(1) resolution | [Eliminating work]({{ '/docs/03-eliminating-work/' | relative_url }}) |
| [`04-zero-copy-layout`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/04-zero-copy-layout) | The recent-scan ledger as a pointer ring versus a contiguous hot-field array, and two counters sharing a cache line versus split onto their own | [Zero-copy data layout]({{ '/docs/04-zero-copy-data-layout/' | relative_url }}) |
| [`05-wait-free-sync`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/05-wait-free-sync) | The scan-to-divert handoff as a mutex-guarded queue versus a wait-free SPSC ring, with an idiomatic Rust lane showing the compile-time safety guarantee | [Wait-free synchronization]({{ '/docs/05-wait-free-synchronization/' | relative_url }}) |
| [`06-exploiting-concurrency`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/06-exploiting-concurrency) | A batch sort decision fanned out sequentially, data-parallel, and task-parallel against a fixed scan-to-divert deadline, with an idiomatic Rust lane showing the data-parallel split as a compiler-checked disjoint borrow | [Exploiting concurrency]({{ '/docs/06-exploiting-concurrency/' | relative_url }}) |
| [`07-caching`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/07-caching) | A barcode-to-route cache in front of a slow backing resolver, measured uncached and across LRU/LFU/FIFO/SIEVE on the same skewed trace, plus TTL staleness across a simulated reroute and a memoized pure dimension classifier | [Caching]({{ '/docs/07-caching/' | relative_url }}) |
| [`08-shard-per-core`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/08-shard-per-core) | An in-flight parcel tracker measured as one shared map behind one lock versus shard-per-core with direct hash routing, then the sharded design again under induced hot-key skew before and after a routing-table rebalance | [Shard-per-core partitioning]({{ '/docs/08-shard-per-core-partitioning/' | relative_url }}) |
| [`09-async-processing`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/09-async-processing) | The scan-to-divert hot path's audit write, synchronous-inline versus handed off to a background event-loop consumer (epoll, batching, a buffer pool, bounded backpressure), plus a backpressure-shedding demo and an idiomatic Rust lane built on async/await and the smol executor | [Asynchronous processing]({{ '/docs/09-asynchronous-processing/' | relative_url }}) |
| [`10-taming-the-host`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/10-taming-the-host) | The scan-to-divert hot path run against a background noise load inside a throwaway KVM guest, untuned against CPU isolation, pinning, SCHED_FIFO scheduling, and memory locking applied individually and combined, plus a cyclictest before/after of the guest's own scheduling latency | [Taming the host]({{ '/docs/10-taming-the-host/' | relative_url }}) |
| [`12-inter-vm-ipc`](https://github.com/{{ site.github_username }}/{{ site.github_repo }}/tree/main/examples/12-inter-vm-ipc) | A parcel-handoff round trip measured between two throwaway KVM guests over three transports, a shared ivshmem region, a vsock socket, and a shared virtio-fs directory, as a latency ladder spanning three orders of magnitude | [Appendix A: sharing memory between virtual machines]({{ '/docs/12-appendix-inter-vm-ipc/' | relative_url }}) |
