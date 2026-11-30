# Appendix B example: one-sided RDMA write (soft-RoCE)

`rdma_write_demo` proves the one-sided RDMA write flow end to end: a client
registers nothing it needs the server to touch, a server registers a buffer and
hands back its remote address plus an `rkey`, and the client writes a known
pattern straight into that remote buffer with the server's CPU never involved.
The server then reads its own buffer back and confirms the bytes arrived.

This is a **correctness** demo, not a performance one. It runs over software RoCE
(`rxe`), which carries out the RDMA verbs in the guest kernel, so its timing is a
software artifact and this demo reports no latency. Real RDMA needs an RDMA NIC
and a lossless fabric, which a single laptop does not have; the appendix explains
what that hardware path delivers and why it stays off the remote CPU.

## Run it

The lab boots two throwaway Fedora KVM guests joined by a private
guest-to-guest link (a qemu `socket` NIC, no host bridge or tap), installs
`rdma-core` and the `rxe` module, and compiles the demo in the guests. It runs
`qemu` directly as your user: no libvirt, no host change, no `sudo` on the host.

```bash
cd examples/13-rdma-remote-memory
./demo.sh provision    # boot the pair; cloud-init installs rdma-core + rxe + gcc
./demo.sh run          # bring up rxe, build in-guest, run the RDMA_WRITE, verify
./demo.sh down         # stop the pair and clean up
```

`run` prints the server's confirmation that the written bytes matched the
expected pattern.

## What the code shows

`rdma_write_demo.c` uses `librdmacm` for connection setup and `libibverbs` for
the transfer:

1. `ibv_reg_mr` pins a buffer and yields an `rkey` and its virtual address.
2. The server sends that `rkey` and address to the client at setup.
3. The client issues `ibv_post_send` with `IBV_WR_RDMA_WRITE`, naming the remote
   address and `rkey`; the data lands in the server's memory with no work posted
   to the server's queue and no interrupt on the server side.
4. The server reads its own buffer and verifies the pattern.

The server's CPU is bypassed for the transfer itself: that is the property the
real hardware path preserves, and the reason one-sided RDMA stays deterministic.

## Why software RoCE, and its limits

`rxe` lets the verbs flow run with no RDMA hardware, so the code runs here
unchanged. It is the wrong choice for a latency-sensitive path: the transfer
goes through the guest kernel's software stack, not a NIC's queue pairs, so it
carries exactly the OS overhead that real RDMA exists to avoid. Treat this demo
as proof the API works, never as a latency measurement.
