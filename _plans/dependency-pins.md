---
title: "Dependency pins"
layout: plan
render_with_liquid: false
---

# Dependency pins

The authoritative pin table for every dependency in this repo: the toolchain,
the Jekyll site, and every per-chapter example. Pin to the exact latest
stable release upstream, never a floating range; when a pin has to hold back
from the newest release, record the reason in the same row. This file is a
stub, filled in by the next relay step (the C++23 toolchain bootstrap) and
updated every time a chapter adds a dependency.

## Site toolchain (filled by r00; see `Gemfile`)

| Dependency | Pin | Reason to hold (if any) |
|---|---|---|
| jekyll | 4.4.1 | |
| kramdown-parser-gfm | 1.1.0 | |
| rouge | 4.7.0 | jekyll 4.4.1 requires `rouge >= 3.0, < 5.0` |
| jekyll-feed | 0.18.0 | |
| jekyll-sitemap | 1.4.0 | |
| jekyll-seo-tag | 2.9.1 | |
| webrick | 1.9.2 | |

## C++23 toolchain (filled by r00)

User-space installs only, unpacked under `.toolchain/` (gitignored) by
`scripts/bootstrap-toolchain.sh`, never the Fedora-packaged compiler on the
host `PATH`: this repo's measured binaries are never built with a toolchain
Fedora's package manager can silently roll forward. `eval
"$(scripts/toolchain-env.sh)"` puts the pinned tools first on `PATH` for a
build. Conan itself is a `pip install --user` into `~/.local/bin`, already
user-space and independent of the Fedora package set. See `versions.env` for
the single-source-of-truth copy of every version below.

| Dependency | Pin | Reason to hold (if any) |
|---|---|---|
| Clang / LLVM | 23.1.6 | surveyed 2026-11-24, upstream latest stable; user-space install, not Fedora's 23.1.5 package |
| CMake | 4.5.1 | surveyed 2026-11-24, upstream latest stable; user-space install from Kitware |
| Ninja | 1.13.2 | surveyed 2026-11-24, upstream latest stable; user-space install from the ninja-build GitHub releases |
| Conan | 2.34.0 | surveyed 2026-11-24, upstream latest stable (PyPI); `pip install --user` |
| GoogleTest / GoogleMock | 1.18.0 | surveyed 2026-11-24, upstream latest stable; pinned in `conanfile.py`, Abseil pinned transitively |
| spdlog | 1.17.0 | surveyed 2026-11-24, upstream latest stable; pinned in `conanfile.py` |

## Rust toolchain (Ch5, Ch6, Ch9 only; filled by r03)

User-space install only, under `.toolchain/rust/` (gitignored, covered by the
existing `.toolchain/` pattern) with its own `RUSTUP_HOME` and `CARGO_HOME`,
installed by `scripts/bootstrap-rust.sh`, never the host's own `~/.rustup` or
`~/.cargo`: the Rust lane is never built with a toolchain this repo does not
pin exactly. `eval "$(scripts/rust-env.sh)"` puts the pinned `rustc`/`cargo`
first on `PATH` for a build. `rust-toolchain.toml` at the repo root carries
the same pin so `rustup` auto-selects it, in CI as well as on the host. See
`versions.env` for the single-source-of-truth copy of the version below.

| Dependency | Pin | Reason to hold (if any) |
|---|---|---|
| rustc / cargo | 1.100.0 | surveyed 2026-11-25, upstream latest stable; user-space install via rustup, not the host's rustup/cargo |

## Per-chapter example dependencies

Filled in as each chapter ships, one block per chapter, naming every
third-party library on that chapter's critical path and confirming its OSS
license.

### Ch9: Asynchronous processing

| Dependency | Pin | License | Reason to hold (if any) |
|---|---|---|---|
| liburing (C++, Conan) | 2.15 | LGPL-2.1-or-later / MIT (dual) | surveyed 2026-11-25, upstream latest stable on conancenter; Linux-only, `find_package(liburing)` QUIET so a build without it falls back to the epoll-driven blocking-writev baseline (see CMakeLists.txt) |
| smol (Rust) | =2.0.2 | Apache-2.0 / MIT (dual) | surveyed 2026-11-25, upstream latest stable on crates.io; the minimal composable async runtime (single-threaded executor + an `async-io` epoll-backed reactor), chosen over tokio because this chapter's lesson is the async model difference itself, not a feature-rich scheduler, and over a fully hand-rolled executor because `smol`'s `Timer`/`Async<File>`/`block_on` map 1:1 onto the C++ lane's timerfd/eventfd/epoll_wait, which is the comparison this chapter needs (see the chapter's "C++/Rust side-by-side") |
| libc (Rust) | =0.2.191 | Apache-2.0 / MIT (dual) | surveyed 2026-11-25, upstream latest stable on crates.io; direct, exact-pinned dependency because `ch09_async_processing` calls `OpenOptionsExt::custom_flags` for `O_DSYNC`, which `std::fs` does not expose (see `Cargo.toml`) |
| grafana/otel-lgtm (observability container) | 0.9.3 | AGPL-3.0 (Grafana) / Apache-2.0 (OTel Collector) | surveyed 2026-11-25, upstream latest stable on Docker Hub; the chapter's local observability stack (see `examples/09-async-processing/observability/docker-compose.yml`) |

### Ch10: Taming the host

Measured entirely inside a throwaway `lowlat-*` KVM guest via
`lgtm-systems-programming`, never on the development host (see CLAUDE.md,
"Never change the development host"). The C++ example itself adds no
third-party library beyond the standard library plus pthreads: every
tuning wrapper (`ch10::tuning`) calls `pthread_setaffinity_np`,
`sched_setscheduler`, and `mlockall` directly, no RT or affinity helper
library taken as a dependency for them.

| Dependency | Pin | License | Reason to hold (if any) |
|---|---|---|---|
| Fedora Cloud Base image | Fedora-Cloud-Base-Generic-45-1.4.x86_64.qcow2 (Fedora 45) | MIT (Fedora distribution terms) | verified at the Fedora mirror 2026-11-27; the guest's base image, provisioned fresh per lab run, never reused across chapters |
| realtime-tests (Fedora package, provides `cyclictest`) | Fedora 45 repository version | GPL-2.0-only | surveyed 2026-11-27; installed inside the guest only (`tune-vm.sh`), never on the host; provides the `cyclictest` binary this chapter's before/after scheduling-latency table is measured with |
| kernel-rt / kernel-rt-core / kernel-rt-modules / kernel-rt-modules-extra (Fedora packages, attempted opportunistically) | latest available via the `@kernel-vanilla/stable` COPR | GPL-2.0-only | attempted by `tune-vm.sh` inside the guest only; Fedora ships no `kernel-rt` package in its own base or updates repositories, so this chapter reaches for the `@kernel-vanilla/stable` COPR instead, and that COPR's chroot can be empty for a given Fedora release, in which case the guest stays on its stock, non-`PREEMPT_RT` kernel and the chapter measures what that stock kernel's own `isolcpus`/`nohz_full`/`SCHED_FIFO`/`mlockall` capabilities can do (see the chapter's "Measure" section) |

### Ch11: Catalog index

Index-only, no runnable example and no `results/` directory: it reuses the
other chapters' own measured numbers, so it adds no new dependency.
