// rdma_write_demo.cpp
//
// One-sided RDMA_WRITE demo over librdmacm (the RDMA connection manager) and
// libibverbs (the verbs API), in C++23. Run between two hosts with RDMA-capable
// NICs; a software RoCE (rxe) device works fine.
//
// The point of a one-sided RDMA_WRITE: the client places data directly into the
// server's registered memory. The server's CPU never touches the bytes in
// flight; it only learns, after the fact, that they arrived. That is the
// opposite of a socket read, where the receiving CPU must call recv() to move
// bytes out of the kernel into user memory.
//
// This is not a benchmark. There is no timing code. It proves the mechanism and
// reads as a reference for the four verbs steps that matter: register memory,
// exchange address and rkey, post an RDMA_WRITE, and confirm it landed with the
// remote CPU uninvolved in the transfer.
//
// Guest-only build (needs libibverbs-devel and librdmacm-devel, which are not
// repo dependencies and are not wired into the repo's CMake/Conan build):
//
//   make                       # see ../Makefile
//   ./rdma_write_demo server <bind-ip>
//   ./rdma_write_demo client <server-ip>
//
// The pure fill/verify logic lives in cpp/include/ch13/rdma_pattern.hpp and is
// tested on the host with no VM (cpp/tests/rdma_pattern_test.cpp).
//
// Same-endianness hosts only: the address, rkey, and length exchanged in the
// connection's private data are sent in host byte order. Fine for two Linux
// x86_64 guests, not portable beyond that.

#include <infiniband/verbs.h>
#include <rdma/rdma_cma.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <iostream>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "ch13/rdma_pattern.hpp"

namespace {

constexpr const char* kRdmaPort = "7471";
constexpr std::size_t kBufLen = 4096;
constexpr std::size_t kDoneMsgLen = 16;
constexpr int kCmTimeoutMs = 2000;

// Carried in the connection's private data (rdma_accept -> the client's
// ESTABLISHED event) so the client learns where it may write and under what
// rkey. This is the whole rkey-exchange step: without it the client has no way
// to address the server's memory at all.
struct remote_buf_info {
  std::uint64_t addr;
  std::uint32_t rkey;
  std::uint32_t length;
};

[[noreturn]] void fail(std::string_view what) {
  throw std::runtime_error(std::format("{}: {}", what, std::strerror(errno)));
}

// RAII wrappers. unique_ptr with a stateless deleter calling the matching
// rdma-core destroy/free. Declaration order in each role function is chosen so
// reverse-order destruction tears verbs objects down safely (QP before PD/CQ,
// MRs before PD, buffers after their MRs).
template <auto DestroyFn>
struct verbs_deleter {
  template <typename T>
  void operator()(T* ptr) const noexcept {
    DestroyFn(ptr);
  }
};

using channel_ptr =
    std::unique_ptr<rdma_event_channel, verbs_deleter<rdma_destroy_event_channel>>;
using id_ptr = std::unique_ptr<rdma_cm_id, verbs_deleter<rdma_destroy_id>>;
using pd_ptr = std::unique_ptr<ibv_pd, verbs_deleter<ibv_dealloc_pd>>;
using cq_ptr = std::unique_ptr<ibv_cq, verbs_deleter<ibv_destroy_cq>>;
using mr_ptr = std::unique_ptr<ibv_mr, verbs_deleter<ibv_dereg_mr>>;

// A queue pair is created against a cm_id and destroyed through it, so it rides
// along with the id rather than owning its own handle.
struct qp_guard {
  rdma_cm_id* id = nullptr;
  qp_guard() = default;
  explicit qp_guard(rdma_cm_id* owner) : id(owner) {}
  qp_guard(const qp_guard&) = delete;
  qp_guard& operator=(const qp_guard&) = delete;
  qp_guard(qp_guard&& other) noexcept : id(other.id) { other.id = nullptr; }
  qp_guard& operator=(qp_guard&&) = delete;
  ~qp_guard() {
    if (id != nullptr && id->qp != nullptr) {
      rdma_destroy_qp(id);
    }
  }
};

struct cm_event {
  rdma_cm_id* id = nullptr;               // set for CONNECT_REQUEST
  std::array<std::byte, 64> priv{};       // a copy of the event's private data
  std::size_t priv_len = 0;
};

// Block for the next CM event, confirm it is the one expected, and copy out the
// new cm_id and private data before acking (the ack frees the event's backing
// memory, private data included).
cm_event wait_for_event(rdma_event_channel* channel, rdma_cm_event_type expected) {
  rdma_cm_event* event = nullptr;
  if (rdma_get_cm_event(channel, &event) != 0) {
    fail("rdma_get_cm_event");
  }
  cm_event out;
  const rdma_cm_event_type got = event->event;
  if (got == expected) {
    out.id = event->id;
    const std::size_t n = std::min<std::size_t>(event->param.conn.private_data_len,
                                                out.priv.size());
    if (n > 0 && event->param.conn.private_data != nullptr) {
      std::memcpy(out.priv.data(), event->param.conn.private_data, n);
      out.priv_len = n;
    }
  }
  rdma_ack_cm_event(event);
  if (got != expected) {
    throw std::runtime_error(std::format("unexpected cm event: got {}, wanted {}",
                                         rdma_event_str(got), rdma_event_str(expected)));
  }
  return out;
}

ibv_qp_init_attr default_qp_attr(ibv_cq* cq) {
  ibv_qp_init_attr attr{};
  attr.send_cq = cq;
  attr.recv_cq = cq;
  attr.qp_type = IBV_QPT_RC;
  attr.cap.max_send_wr = 4;
  attr.cap.max_recv_wr = 4;
  attr.cap.max_send_sge = 1;
  attr.cap.max_recv_sge = 1;
  return attr;
}

// Busy-poll one completion and insist it succeeded. rxe has no completion
// channel wired here, so a spin is the simplest correct wait.
void poll_one(ibv_cq* cq, std::string_view what) {
  ibv_wc wc{};
  int n = 0;
  while ((n = ibv_poll_cq(cq, 1, &wc)) == 0) {
  }
  if (n < 0) {
    throw std::runtime_error(std::format("{}: ibv_poll_cq failed", what));
  }
  if (wc.status != IBV_WC_SUCCESS) {
    throw std::runtime_error(
        std::format("{}: completion failed: {}", what, ibv_wc_status_str(wc.status)));
  }
}

void run_server(const char* bind_ip) {
  channel_ptr channel{rdma_create_event_channel()};
  if (!channel) {
    fail("rdma_create_event_channel");
  }

  rdma_cm_id* raw_listen = nullptr;
  if (rdma_create_id(channel.get(), &raw_listen, nullptr, RDMA_PS_TCP) != 0) {
    fail("rdma_create_id");
  }
  id_ptr listen_id{raw_listen};

  rdma_addrinfo hints{};
  hints.ai_flags = RAI_PASSIVE;
  hints.ai_port_space = RDMA_PS_TCP;
  rdma_addrinfo* res = nullptr;
  if (rdma_getaddrinfo(bind_ip, kRdmaPort, &hints, &res) != 0) {
    fail(std::format("rdma_getaddrinfo({})", bind_ip).c_str());
  }
  const int bind_rc = rdma_bind_addr(listen_id.get(), res->ai_src_addr);
  rdma_freeaddrinfo(res);
  if (bind_rc != 0) {
    fail("rdma_bind_addr");
  }
  if (rdma_listen(listen_id.get(), 1) != 0) {
    fail("rdma_listen");
  }
  std::cout << std::format("server: listening on {}:{}\n", bind_ip, kRdmaPort);

  // A fresh cm_id for this one connection, bound to whatever device the client
  // reached us through. Every verbs object below is created against conn's
  // context, not the listener's.
  id_ptr conn{wait_for_event(channel.get(), RDMA_CM_EVENT_CONNECT_REQUEST).id};

  pd_ptr pd{ibv_alloc_pd(conn->verbs)};
  if (!pd) {
    fail("ibv_alloc_pd");
  }
  cq_ptr cq{ibv_create_cq(conn->verbs, 8, nullptr, nullptr, 0)};
  if (!cq) {
    fail("ibv_create_cq");
  }

  std::vector<std::byte> data_buf(kBufLen, std::byte{0});
  std::vector<std::byte> msg_buf(kDoneMsgLen, std::byte{0});

  // The registration step. LOCAL_WRITE lets the local QP write into the buffer
  // (needed for the recv below). REMOTE_WRITE is what lets the client's
  // RDMA_WRITE land here directly, bypassing this process; without it the NIC
  // rejects the write.
  mr_ptr data_mr{ibv_reg_mr(pd.get(), data_buf.data(), data_buf.size(),
                            IBV_ACCESS_LOCAL_WRITE | IBV_ACCESS_REMOTE_WRITE)};
  if (!data_mr) {
    fail("ibv_reg_mr(data)");
  }
  mr_ptr msg_mr{ibv_reg_mr(pd.get(), msg_buf.data(), msg_buf.size(),
                           IBV_ACCESS_LOCAL_WRITE)};
  if (!msg_mr) {
    fail("ibv_reg_mr(msg)");
  }

  ibv_qp_init_attr qp_attr = default_qp_attr(cq.get());
  if (rdma_create_qp(conn.get(), pd.get(), &qp_attr) != 0) {
    fail("rdma_create_qp");
  }
  qp_guard qp{conn.get()};

  // Post the recv for the client's "done" message before accepting: the client
  // may send it the moment the connection is up, and a recv must already be
  // queued or the message has nowhere to land.
  {
    ibv_sge sge{};
    sge.addr = reinterpret_cast<std::uintptr_t>(msg_buf.data());
    sge.length = static_cast<std::uint32_t>(msg_buf.size());
    sge.lkey = msg_mr->lkey;
    ibv_recv_wr wr{};
    wr.wr_id = 1;
    wr.sg_list = &sge;
    wr.num_sge = 1;
    ibv_recv_wr* bad = nullptr;
    if (ibv_post_recv(conn->qp, &wr, &bad) != 0) {
      fail("ibv_post_recv");
    }
  }

  // The rkey exchange rides on the accept's private data: tell the client where
  // to write and under what rkey, with no extra round trip.
  remote_buf_info info{};
  info.addr = reinterpret_cast<std::uint64_t>(data_buf.data());
  info.rkey = data_mr->rkey;
  info.length = static_cast<std::uint32_t>(data_buf.size());
  rdma_conn_param conn_param{};
  conn_param.private_data = &info;
  conn_param.private_data_len = sizeof(info);
  conn_param.responder_resources = 1;
  conn_param.initiator_depth = 1;
  conn_param.rnr_retry_count = 7;
  if (rdma_accept(conn.get(), &conn_param) != 0) {
    fail("rdma_accept");
  }
  wait_for_event(channel.get(), RDMA_CM_EVENT_ESTABLISHED);
  std::cout << std::format("server: established, buffer exposed with rkey 0x{:x}\n",
                           data_mr->rkey);

  // Block until the client's RDMA_WRITE has landed. We learn this from the
  // completion of the recv posted above, not by polling our own memory. The
  // client issues the RDMA_WRITE and then a SEND on the same queue pair; RC
  // ordering guarantees the write's payload is in place before that SEND is
  // delivered. This CPU never touches the data in transit, only its arrival.
  poll_one(cq.get(), "recv");
  std::cout << "server: done signal received, verifying buffer contents\n";

  const std::size_t matched = ch13::verify_pattern(data_buf);
  if (matched != data_buf.size()) {
    throw std::runtime_error(
        std::format("RDMA WRITE mismatch: first bad byte at offset {}", matched));
  }
  std::cout << std::format("RDMA WRITE verified: {} bytes matched\n", matched);

  rdma_disconnect(conn.get());
  try {
    wait_for_event(channel.get(), RDMA_CM_EVENT_DISCONNECTED);
  } catch (const std::exception&) {
    std::cerr << "server: warning, did not observe a clean disconnect\n";
  }
}

void run_client(const char* server_ip) {
  channel_ptr channel{rdma_create_event_channel()};
  if (!channel) {
    fail("rdma_create_event_channel");
  }

  rdma_cm_id* raw_id = nullptr;
  if (rdma_create_id(channel.get(), &raw_id, nullptr, RDMA_PS_TCP) != 0) {
    fail("rdma_create_id");
  }
  id_ptr id{raw_id};

  rdma_addrinfo hints{};
  hints.ai_port_space = RDMA_PS_TCP;
  rdma_addrinfo* res = nullptr;
  if (rdma_getaddrinfo(server_ip, kRdmaPort, &hints, &res) != 0) {
    fail(std::format("rdma_getaddrinfo({})", server_ip).c_str());
  }
  const int resolve_rc = rdma_resolve_addr(id.get(), nullptr, res->ai_dst_addr, kCmTimeoutMs);
  rdma_freeaddrinfo(res);
  if (resolve_rc != 0) {
    fail("rdma_resolve_addr");
  }
  wait_for_event(channel.get(), RDMA_CM_EVENT_ADDR_RESOLVED);
  if (rdma_resolve_route(id.get(), kCmTimeoutMs) != 0) {
    fail("rdma_resolve_route");
  }
  wait_for_event(channel.get(), RDMA_CM_EVENT_ROUTE_RESOLVED);

  pd_ptr pd{ibv_alloc_pd(id->verbs)};
  if (!pd) {
    fail("ibv_alloc_pd");
  }
  cq_ptr cq{ibv_create_cq(id->verbs, 8, nullptr, nullptr, 0)};
  if (!cq) {
    fail("ibv_create_cq");
  }

  std::vector<std::byte> data_buf(kBufLen);
  ch13::fill_pattern(data_buf);
  std::vector<std::byte> msg_buf(kDoneMsgLen, std::byte{0});
  constexpr std::string_view done = "done";
  std::memcpy(msg_buf.data(), done.data(), done.size());

  // Only LOCAL_WRITE: this buffer is the source of an RDMA_WRITE, never a remote
  // target, so it needs no REMOTE_* flag.
  mr_ptr data_mr{ibv_reg_mr(pd.get(), data_buf.data(), data_buf.size(),
                            IBV_ACCESS_LOCAL_WRITE)};
  if (!data_mr) {
    fail("ibv_reg_mr(data)");
  }
  mr_ptr msg_mr{ibv_reg_mr(pd.get(), msg_buf.data(), msg_buf.size(),
                           IBV_ACCESS_LOCAL_WRITE)};
  if (!msg_mr) {
    fail("ibv_reg_mr(msg)");
  }

  ibv_qp_init_attr qp_attr = default_qp_attr(cq.get());
  if (rdma_create_qp(id.get(), pd.get(), &qp_attr) != 0) {
    fail("rdma_create_qp");
  }
  qp_guard qp{id.get()};

  rdma_conn_param conn_param{};
  conn_param.responder_resources = 1;
  conn_param.initiator_depth = 1;
  conn_param.retry_count = 7;
  conn_param.rnr_retry_count = 7;
  if (rdma_connect(id.get(), &conn_param) != 0) {
    fail("rdma_connect");
  }

  // Pull the server's buffer address and rkey out of the ESTABLISHED event's
  // private data. From here the client can address the server's memory directly.
  const cm_event established = wait_for_event(channel.get(), RDMA_CM_EVENT_ESTABLISHED);
  remote_buf_info remote{};
  if (established.priv_len < sizeof(remote)) {
    throw std::runtime_error("client: server sent no buffer info in private data");
  }
  std::memcpy(&remote, established.priv.data(), sizeof(remote));
  if (remote.length < kBufLen) {
    throw std::runtime_error(
        std::format("client: server buffer too small ({} < {})", remote.length, kBufLen));
  }
  std::cout << std::format("client: connected, remote buffer rkey 0x{:x}\n", remote.rkey);

  // The one-sided write: the whole point of the demo. The server's CPU does
  // nothing while this completes. opcode IBV_WR_RDMA_WRITE places data_buf's
  // contents directly into the server's registered memory at remote.addr,
  // authorized by remote.rkey. No request/response round trip, no remote recv.
  {
    ibv_sge sge{};
    sge.addr = reinterpret_cast<std::uintptr_t>(data_buf.data());
    sge.length = static_cast<std::uint32_t>(data_buf.size());
    sge.lkey = data_mr->lkey;
    ibv_send_wr wr{};
    wr.wr_id = 1;
    wr.sg_list = &sge;
    wr.num_sge = 1;
    wr.opcode = IBV_WR_RDMA_WRITE;
    wr.send_flags = IBV_SEND_SIGNALED;
    wr.wr.rdma.remote_addr = remote.addr;
    wr.wr.rdma.rkey = remote.rkey;
    ibv_send_wr* bad = nullptr;
    if (ibv_post_send(id->qp, &wr, &bad) != 0) {
      fail("ibv_post_send(RDMA_WRITE)");
    }
    poll_one(cq.get(), "RDMA_WRITE");
  }
  std::cout << "client: RDMA_WRITE completed locally, sending done signal\n";

  // A plain SEND after the write on the same QP. RC ordering guarantees the
  // server's matching recv will not complete until the write's data is already
  // in place, so the server treats the recv's arrival as proof the write landed.
  {
    ibv_sge sge{};
    sge.addr = reinterpret_cast<std::uintptr_t>(msg_buf.data());
    sge.length = static_cast<std::uint32_t>(msg_buf.size());
    sge.lkey = msg_mr->lkey;
    ibv_send_wr wr{};
    wr.wr_id = 2;
    wr.sg_list = &sge;
    wr.num_sge = 1;
    wr.opcode = IBV_WR_SEND;
    wr.send_flags = IBV_SEND_SIGNALED;
    ibv_send_wr* bad = nullptr;
    if (ibv_post_send(id->qp, &wr, &bad) != 0) {
      fail("ibv_post_send(SEND)");
    }
    poll_one(cq.get(), "SEND");
  }

  rdma_disconnect(id.get());
  try {
    wait_for_event(channel.get(), RDMA_CM_EVENT_DISCONNECTED);
  } catch (const std::exception&) {
    std::cerr << "client: warning, did not observe a clean disconnect\n";
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::vector<std::string_view> args(argv, argv + argc);
  if (args.size() != 3) {
    std::cerr << std::format("usage:\n  {0} server <bind-ip>\n  {0} client <server-ip>\n",
                             args.empty() ? "rdma_write_demo" : args[0]);
    return 1;
  }
  try {
    if (args[1] == "server") {
      run_server(std::string(args[2]).c_str());
      return 0;
    }
    if (args[1] == "client") {
      run_client(std::string(args[2]).c_str());
      return 0;
    }
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
  std::cerr << std::format("unknown role '{}'\n", args[1]);
  return 1;
}
