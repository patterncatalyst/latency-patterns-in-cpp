# Appendix A example: inter-VM IPC, measured

`ipc_bench` measures a parcel-handoff round trip between two throwaway KVM
guests, three ways, and writes each distribution into `results/`. It is the
runnable half of the "sharing memory between virtual machines" appendix.

Every number is measured on two 2-vCPU KVM guests, so it is VM-shaped and not
comparable to bare metal. The round trip is timed on the client's own
`steady_clock`, so no cross-machine clock skew enters the number; the one-way
figure is reported as half the round trip and labelled as derived, never
measured directly.

## The three transports

| Lane | Path | Kernel in the data path? |
|---|---|---|
| `ivshmem` | both guests mmap one shared PCI BAR (backed by a `/dev/shm` file); a lock-free SPSC ring lives in it | no |
| `vsock` | guest `AF_VSOCK` socket to a host echo, and back | yes, the socket layer |
| `virtiofs` | guest writes a file through `virtiofsd` to a host tmpfs; the other guest reads it | yes, the whole VFS plus two `virtiofsd` hops |

## Prerequisites

Everything runs as your own user; nothing here changes the host.

- A Linux workstation with KVM enabled (`/dev/kvm` usable by your user) and
  `qemu-system-x86_64`.
- `/dev/vhost-vsock` usable by your user (for the vsock lane) and a writable
  `/dev/shm` tmpfs (the ivshmem region is a `/dev/shm` file, never host
  HugePages).
- `virtiofsd` available for the virtio-fs lane, and `cloud-localds` plus a
  Fedora cloud image for the lab scripts under `scripts/lab/`.
- The repo's pinned C++ toolchain (run `scripts/bootstrap-toolchain.sh` once) to
  build the benchmark; the guests need no compiler because the binary ships in
  statically linked.

## Run it

The lab runs `qemu-system-x86_64` directly as your user. It needs no libvirt, no
`sudo` on the host, and changes nothing on the host: `/dev/kvm`,
`/dev/vhost-vsock`, and `/dev/shm` are all usable unprivileged here, and the
ivshmem region is a `/dev/shm` tmpfs file, never host HugePages.

```bash
cd examples/12-inter-vm-ipc
./demo.sh build        # host: static libc++ ipc_bench (runs on the older-glibc guest)
./demo.sh provision    # boot the two-guest pair (shared ivshmem + vsock + virtio-fs)
./demo.sh run          # ship the binary, run all three lanes, write results/
./demo.sh down         # stop the pair and clean up
```

`run` reports the `rtt_p50_us` ladder and checks `protocol_errors=0` on every
lane. The in-guest benchmark runs under the guest's own `sudo` (the ivshmem lane
mmaps the device BAR, which is root-only in the guest); nothing on the host is
privileged.

## The `ipc_bench` contract

`ipc_bench <mode> [--dir <path>] [--cid <n>] [--port <n>]`

| Mode | Where it runs | Notes |
|---|---|---|
| `ivshmem-echo` | guest B | the initializer: zeroes the region, builds the rings, publishes a ready flag |
| `ivshmem-client` | guest A | attaches, times the ring round trip |
| `vsock-echo` | host | binds `VMADDR_CID_ANY` on `--port` (default 9999) |
| `vsock-client` | guest A | connects to `--cid` (default 2, the host) `--port` |
| `virtiofs-echo` | guest B | polls the shared dir for requests, writes responses |
| `virtiofs-client` | guest A | writes a request file, polls for the response |

Environment overrides (set the same on the client and the echo side):
`IPC_ITERATIONS` (measured round trips), `IPC_WARMUP` (unmeasured first
iterations), `IPC_RECORD_BYTES` (payload on top of the 16-byte header).

## Tests

The lock-free ring logic has a `GoogleTest` (`ShmRing`) that runs in-process,
with no VM: it drives a producer and a consumer `jthread` over one ring and
asserts every record arrives exactly once, in order, with nothing lost or
duplicated. It is clean under the ASan/UBSan and TSan lanes.

```bash
ctest --preset default -R ShmRing
```
