# Appendix B example: one-sided RDMA write (soft-RoCE)

`rdma_write_demo` proves the one-sided RDMA write flow end to end: a server
registers a buffer and hands back its remote address plus an `rkey`, and the
client writes a known pattern straight into that remote buffer with the server's
CPU never involved. The server then reads its own buffer back and confirms the
bytes arrived.

This is a **correctness** demo, not a performance one. It runs over software RoCE
(`rxe`), which carries out the RDMA verbs in the guest kernel, so its timing is a
software artifact and this demo reports no latency. Real RDMA needs an RDMA NIC
and a lossless fabric, which a single laptop does not have; the appendix explains
what that hardware path delivers and why it stays off the remote CPU.

## Prerequisites

Everything runs as your own user; nothing here changes the host.

- A Linux workstation with KVM enabled (`/dev/kvm` readable and writable by your
  user) and `qemu-system-x86_64` installed.
- `cloud-localds` (from `cloud-utils`) and a Fedora cloud image, which the lab
  scripts under `scripts/lab/` use to boot the two throwaway guests.
- Enough free RAM for two small guests (about 2 GB each).
- No RDMA hardware, and no packages installed on the host: each guest installs
  `rdma-core`, `libibverbs-devel`, `librdmacm-devel`, `gcc-c++`, and the `rxe`
  module itself, at first boot through cloud-init.

The one-sided RDMA program is C++23 and is compiled inside the guests, not by the
repo's CMake/Conan build (libibverbs and librdmacm are not repo dependencies).
Only its pure verification-pattern logic builds and tests on the host.

## Run it

The lab boots two throwaway Fedora KVM guests joined by a private
guest-to-guest link (a qemu `socket` NIC, no host bridge or tap), installs
`rdma-core` and the `rxe` module, and compiles the demo in the guests. It runs
`qemu` directly as your user: no libvirt, no host change, no `sudo` on the host.

```bash
cd examples/13-rdma-remote-memory
./demo.sh provision    # boot the pair; cloud-init installs rdma-core + rxe + g++
./demo.sh run          # bring up rxe, build in-guest, run the RDMA_WRITE, verify
./demo.sh down         # stop the pair and clean up
```

`run` prints the server's confirmation that the written bytes matched the
expected pattern: `RDMA WRITE verified: 4096 bytes matched`.

## What the code shows

`cpp/rdma_write_demo.cpp` is idiomatic C++23 over `librdmacm` (connection setup)
and `libibverbs` (the transfer), with RAII wrappers owning every verbs object so
teardown is automatic:

1. `ibv_reg_mr` pins a buffer and yields an `rkey` and its virtual address.
2. The server sends that `rkey` and address to the client in the connection's
   private data at setup.
3. The client issues `ibv_post_send` with `IBV_WR_RDMA_WRITE`, naming the remote
   address and `rkey`; the data lands in the server's memory with no work posted
   to the server's queue and no interrupt on the server side.
4. The server reads its own buffer and verifies the pattern.

The server's CPU is bypassed for the transfer itself: that is the property the
real hardware path preserves, and the reason one-sided RDMA stays deterministic.

## The pattern, tested without a VM

The deterministic fill-and-verify pattern both sides agree on lives in
`cpp/include/ch13/rdma_pattern.hpp`. It is pure logic with no RDMA headers, so it
builds and tests on the host with no VM and no rdma-core:

```bash
ctest --preset default -R RdmaPattern
```

The verbs program includes the same header in the guest, so the bytes the client
fills are exactly the bytes the server checks.

## Why software RoCE, and its limits

`rxe` lets the verbs flow run with no RDMA hardware, so the code runs here
unchanged. It is the wrong choice for a latency-sensitive path: the transfer
goes through the guest kernel's software stack, not a NIC's queue pairs, so it
carries exactly the OS overhead that real RDMA exists to avoid. Treat this demo
as proof the API works, never as a latency measurement.
