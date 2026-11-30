/*
 * rdma_write_demo.c
 *
 * Minimal one-sided RDMA_WRITE demo over librdmacm (RDMA connection
 * manager) and libibverbs (the RDMA verbs API). Run between two hosts
 * with RDMA-capable NICs (a soft-RoCE rxe device works fine).
 *
 * The point of a one-sided RDMA_WRITE: the client places data directly
 * into the server's registered memory. The server's CPU never touches
 * the bytes in flight; it only learns, after the fact, that they arrived.
 * That is the opposite of a normal socket read, where the receiving CPU
 * must call recv() to move bytes out of the kernel into user memory.
 *
 * This program is not a benchmark. There is no timing code. It exists to
 * prove the mechanism works and to read as a reference for the four
 * verbs steps that matter: register memory, exchange address and rkey,
 * post an RDMA_WRITE, and confirm it landed without the remote CPU doing
 * the transfer itself.
 *
 * Build in the guest (not through the repo's CMake/Conan build; this
 * needs libibverbs-devel and librdmacm-devel, which are not repo
 * dependencies):
 *
 *   make
 *
 * Usage:
 *   rdma_write_demo server <bind-ip>
 *   rdma_write_demo client <server-ip>
 *
 * Run the server first. It prints a success line once the client's
 * RDMA_WRITE has landed and the pattern checks out:
 *
 *   RDMA WRITE verified: 4096 bytes matched
 *
 * Same-endianness hosts only: the address, rkey, and length exchanged
 * in the connection's private data are sent in host byte order, with no
 * conversion. Fine for two Linux x86_64 guests, not portable beyond that.
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <infiniband/verbs.h>
#include <rdma/rdma_cma.h>

#define RDMA_PORT     "7471"
#define BUF_LEN       4096u
#define DONE_MSG_LEN  16u
#define CM_TIMEOUT_MS 2000
#define PATTERN_SEED  0x2bu

/*
 * Carried in the connection's private data (rdma_accept -> rdma_connect's
 * ESTABLISHED event) so the client learns where it is allowed to write
 * and under what rkey. This is the whole "rkey exchange" step: without
 * it the client has no way to address the server's memory at all.
 */
struct remote_buf_info {
    uint64_t addr;
    uint32_t rkey;
    uint32_t length;
};

/* Deterministic pattern, known to both sides, so a successful RDMA_WRITE
 * can be verified without ever sending the data over a normal channel. */
static void fill_pattern(unsigned char *buf, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        buf[i] = (unsigned char)((i * 7u + PATTERN_SEED) & 0xffu);
    }
}

/* Returns the number of leading bytes that match the expected pattern.
 * Equal to len on a full match. */
static size_t verify_pattern(const unsigned char *buf, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        unsigned char expected = (unsigned char)((i * 7u + PATTERN_SEED) & 0xffu);

        if (buf[i] != expected) {
            return i;
        }
    }
    return len;
}

/*
 * Block for the next CM event, confirm it is the one we expect, and hand
 * back the new cm_id (for CONNECT_REQUEST) and/or a copy of its private
 * data. The private data must be copied out before rdma_ack_cm_event(),
 * which frees the event's backing memory, including the private data
 * buffer the event struct points to.
 */
static int wait_for_event(struct rdma_event_channel *channel,
                           enum rdma_cm_event_type expected,
                           struct rdma_cm_id **out_id,
                           void *priv_out, size_t priv_out_len)
{
    struct rdma_cm_event *event;

    if (rdma_get_cm_event(channel, &event) != 0) {
        fprintf(stderr, "rdma_get_cm_event: %s\n", strerror(errno));
        return -1;
    }

    if (event->event != expected) {
        fprintf(stderr, "unexpected cm event: got %s, wanted %s\n",
                rdma_event_str(event->event), rdma_event_str(expected));
        rdma_ack_cm_event(event);
        return -1;
    }

    if (out_id != NULL) {
        *out_id = event->id;
    }

    if (priv_out != NULL) {
        size_t n = event->param.conn.private_data_len;

        if (n > priv_out_len) {
            n = priv_out_len;
        }
        memset(priv_out, 0, priv_out_len);
        if (n > 0 && event->param.conn.private_data != NULL) {
            memcpy(priv_out, event->param.conn.private_data, n);
        }
    }

    rdma_ack_cm_event(event);
    return 0;
}

static int run_server(const char *bind_ip)
{
    struct rdma_event_channel *channel = NULL;
    struct rdma_cm_id *listen_id = NULL;
    struct rdma_cm_id *conn_id = NULL;
    struct rdma_addrinfo *res = NULL;
    struct ibv_pd *pd = NULL;
    struct ibv_cq *cq = NULL;
    struct ibv_mr *data_mr = NULL;
    struct ibv_mr *msg_mr = NULL;
    unsigned char *data_buf = NULL;
    char *msg_buf = NULL;
    int rc = 1;

    channel = rdma_create_event_channel();
    if (channel == NULL) {
        fprintf(stderr, "rdma_create_event_channel: %s\n", strerror(errno));
        goto cleanup;
    }

    if (rdma_create_id(channel, &listen_id, NULL, RDMA_PS_TCP) != 0) {
        fprintf(stderr, "rdma_create_id: %s\n", strerror(errno));
        goto cleanup;
    }

    {
        struct rdma_addrinfo hints;

        memset(&hints, 0, sizeof(hints));
        hints.ai_flags = RAI_PASSIVE;
        hints.ai_port_space = RDMA_PS_TCP;
        if (rdma_getaddrinfo(bind_ip, RDMA_PORT, &hints, &res) != 0) {
            fprintf(stderr, "rdma_getaddrinfo(%s): %s\n", bind_ip, strerror(errno));
            goto cleanup;
        }
    }

    if (rdma_bind_addr(listen_id, res->ai_src_addr) != 0) {
        fprintf(stderr, "rdma_bind_addr: %s\n", strerror(errno));
        goto cleanup;
    }
    rdma_freeaddrinfo(res);
    res = NULL;

    if (rdma_listen(listen_id, 1) != 0) {
        fprintf(stderr, "rdma_listen: %s\n", strerror(errno));
        goto cleanup;
    }

    printf("server: listening on %s:%s\n", bind_ip, RDMA_PORT);

    if (wait_for_event(channel, RDMA_CM_EVENT_CONNECT_REQUEST, &conn_id, NULL, 0) != 0) {
        goto cleanup;
    }

    /* conn_id is a fresh cm_id for this one connection, bound to whatever
     * device the client reached us through. Every verbs object below is
     * created against conn_id->verbs, not listen_id. */
    pd = ibv_alloc_pd(conn_id->verbs);
    if (pd == NULL) {
        fprintf(stderr, "ibv_alloc_pd: %s\n", strerror(errno));
        goto cleanup;
    }

    cq = ibv_create_cq(conn_id->verbs, 8, NULL, NULL, 0);
    if (cq == NULL) {
        fprintf(stderr, "ibv_create_cq: %s\n", strerror(errno));
        goto cleanup;
    }

    data_buf = calloc(1, BUF_LEN);
    if (data_buf == NULL) {
        fprintf(stderr, "calloc(data_buf) failed\n");
        goto cleanup;
    }

    msg_buf = calloc(1, DONE_MSG_LEN);
    if (msg_buf == NULL) {
        fprintf(stderr, "calloc(msg_buf) failed\n");
        goto cleanup;
    }

    /* This is the registration step. LOCAL_WRITE lets the local QP write
     * into the buffer (needed for the recv below). REMOTE_WRITE is what
     * lets the *client's* RDMA_WRITE land here directly, bypassing this
     * process entirely. Without REMOTE_WRITE the client's write would be
     * rejected by the NIC. */
    data_mr = ibv_reg_mr(pd, data_buf, BUF_LEN,
                          IBV_ACCESS_LOCAL_WRITE | IBV_ACCESS_REMOTE_WRITE);
    if (data_mr == NULL) {
        fprintf(stderr, "ibv_reg_mr(data): %s\n", strerror(errno));
        goto cleanup;
    }

    msg_mr = ibv_reg_mr(pd, msg_buf, DONE_MSG_LEN, IBV_ACCESS_LOCAL_WRITE);
    if (msg_mr == NULL) {
        fprintf(stderr, "ibv_reg_mr(msg): %s\n", strerror(errno));
        goto cleanup;
    }

    {
        struct ibv_qp_init_attr qp_attr;

        memset(&qp_attr, 0, sizeof(qp_attr));
        qp_attr.send_cq = cq;
        qp_attr.recv_cq = cq;
        qp_attr.qp_type = IBV_QPT_RC;
        qp_attr.cap.max_send_wr = 4;
        qp_attr.cap.max_recv_wr = 4;
        qp_attr.cap.max_send_sge = 1;
        qp_attr.cap.max_recv_sge = 1;

        if (rdma_create_qp(conn_id, pd, &qp_attr) != 0) {
            fprintf(stderr, "rdma_create_qp: %s\n", strerror(errno));
            goto cleanup;
        }
    }

    /* Post the receive for the client's "done" message before accepting.
     * The client may send it the moment the connection is up, and a
     * recv must already be queued or the message has nowhere to land. */
    {
        struct ibv_sge sge;
        struct ibv_recv_wr wr;
        struct ibv_recv_wr *bad_wr = NULL;

        memset(&sge, 0, sizeof(sge));
        sge.addr = (uintptr_t)msg_buf;
        sge.length = DONE_MSG_LEN;
        sge.lkey = msg_mr->lkey;

        memset(&wr, 0, sizeof(wr));
        wr.wr_id = 1;
        wr.sg_list = &sge;
        wr.num_sge = 1;

        if (ibv_post_recv(conn_id->qp, &wr, &bad_wr) != 0) {
            fprintf(stderr, "ibv_post_recv: %s\n", strerror(errno));
            goto cleanup;
        }
    }

    /* The rkey exchange: tell the client where to RDMA_WRITE and under
     * what rkey, riding on the accept's private data. No extra send or
     * recv round trip is needed just to hand over an address. */
    {
        struct remote_buf_info info;
        struct rdma_conn_param conn_param;

        info.addr = (uint64_t)(uintptr_t)data_buf;
        info.rkey = data_mr->rkey;
        info.length = BUF_LEN;

        memset(&conn_param, 0, sizeof(conn_param));
        conn_param.private_data = &info;
        conn_param.private_data_len = sizeof(info);
        conn_param.responder_resources = 1;
        conn_param.initiator_depth = 1;
        conn_param.rnr_retry_count = 7;

        if (rdma_accept(conn_id, &conn_param) != 0) {
            fprintf(stderr, "rdma_accept: %s\n", strerror(errno));
            goto cleanup;
        }
    }

    if (wait_for_event(channel, RDMA_CM_EVENT_ESTABLISHED, NULL, NULL, 0) != 0) {
        goto cleanup;
    }

    printf("server: connection established, buffer at %p exposed with rkey 0x%x\n",
           (void *)data_buf, data_mr->rkey);

    /* Block until the client's RDMA_WRITE has landed. We learn this from
     * the completion of the recv posted above, not by polling our own
     * memory. The client issues the RDMA_WRITE and then a SEND on the
     * same queue pair; RC ordering guarantees the write's payload is
     * placed into our memory before that SEND's message is delivered to
     * us. This CPU never touches the data in transit, only its arrival. */
    {
        struct ibv_wc wc;
        int n;

        do {
            n = ibv_poll_cq(cq, 1, &wc);
        } while (n == 0);

        if (n < 0) {
            fprintf(stderr, "ibv_poll_cq failed\n");
            goto cleanup;
        }
        if (wc.status != IBV_WC_SUCCESS) {
            fprintf(stderr, "recv completion failed: %s\n", ibv_wc_status_str(wc.status));
            goto cleanup;
        }
    }

    printf("server: done signal received, verifying buffer contents\n");

    {
        size_t matched = verify_pattern(data_buf, BUF_LEN);

        if (matched == BUF_LEN) {
            printf("RDMA WRITE verified: %zu bytes matched\n", matched);
        } else {
            fprintf(stderr, "RDMA WRITE mismatch: first bad byte at offset %zu\n", matched);
            goto cleanup;
        }
    }

    rdma_disconnect(conn_id);
    {
        struct rdma_cm_id *dummy;

        if (wait_for_event(channel, RDMA_CM_EVENT_DISCONNECTED, &dummy, NULL, 0) != 0) {
            fprintf(stderr, "server: warning, did not observe a clean disconnect\n");
        }
    }

    rc = 0;

cleanup:
    if (msg_mr != NULL) {
        ibv_dereg_mr(msg_mr);
    }
    if (data_mr != NULL) {
        ibv_dereg_mr(data_mr);
    }
    free(msg_buf);
    free(data_buf);
    if (conn_id != NULL && conn_id->qp != NULL) {
        rdma_destroy_qp(conn_id);
    }
    if (cq != NULL) {
        ibv_destroy_cq(cq);
    }
    if (pd != NULL) {
        ibv_dealloc_pd(pd);
    }
    if (res != NULL) {
        rdma_freeaddrinfo(res);
    }
    if (conn_id != NULL) {
        rdma_destroy_id(conn_id);
    }
    if (listen_id != NULL) {
        rdma_destroy_id(listen_id);
    }
    if (channel != NULL) {
        rdma_destroy_event_channel(channel);
    }
    return rc;
}

static int run_client(const char *server_ip)
{
    struct rdma_event_channel *channel = NULL;
    struct rdma_cm_id *id = NULL;
    struct rdma_addrinfo *res = NULL;
    struct ibv_pd *pd = NULL;
    struct ibv_cq *cq = NULL;
    struct ibv_mr *data_mr = NULL;
    struct ibv_mr *msg_mr = NULL;
    unsigned char *data_buf = NULL;
    char *msg_buf = NULL;
    struct remote_buf_info remote;
    int rc = 1;

    memset(&remote, 0, sizeof(remote));

    channel = rdma_create_event_channel();
    if (channel == NULL) {
        fprintf(stderr, "rdma_create_event_channel: %s\n", strerror(errno));
        goto cleanup;
    }

    if (rdma_create_id(channel, &id, NULL, RDMA_PS_TCP) != 0) {
        fprintf(stderr, "rdma_create_id: %s\n", strerror(errno));
        goto cleanup;
    }

    {
        struct rdma_addrinfo hints;

        memset(&hints, 0, sizeof(hints));
        hints.ai_port_space = RDMA_PS_TCP;
        if (rdma_getaddrinfo(server_ip, RDMA_PORT, &hints, &res) != 0) {
            fprintf(stderr, "rdma_getaddrinfo(%s): %s\n", server_ip, strerror(errno));
            goto cleanup;
        }
    }

    if (rdma_resolve_addr(id, NULL, res->ai_dst_addr, CM_TIMEOUT_MS) != 0) {
        fprintf(stderr, "rdma_resolve_addr: %s\n", strerror(errno));
        goto cleanup;
    }
    if (wait_for_event(channel, RDMA_CM_EVENT_ADDR_RESOLVED, NULL, NULL, 0) != 0) {
        goto cleanup;
    }

    if (rdma_resolve_route(id, CM_TIMEOUT_MS) != 0) {
        fprintf(stderr, "rdma_resolve_route: %s\n", strerror(errno));
        goto cleanup;
    }
    if (wait_for_event(channel, RDMA_CM_EVENT_ROUTE_RESOLVED, NULL, NULL, 0) != 0) {
        goto cleanup;
    }

    rdma_freeaddrinfo(res);
    res = NULL;

    pd = ibv_alloc_pd(id->verbs);
    if (pd == NULL) {
        fprintf(stderr, "ibv_alloc_pd: %s\n", strerror(errno));
        goto cleanup;
    }

    cq = ibv_create_cq(id->verbs, 8, NULL, NULL, 0);
    if (cq == NULL) {
        fprintf(stderr, "ibv_create_cq: %s\n", strerror(errno));
        goto cleanup;
    }

    data_buf = malloc(BUF_LEN);
    if (data_buf == NULL) {
        fprintf(stderr, "malloc(data_buf) failed\n");
        goto cleanup;
    }
    fill_pattern(data_buf, BUF_LEN);

    msg_buf = calloc(1, DONE_MSG_LEN);
    if (msg_buf == NULL) {
        fprintf(stderr, "calloc(msg_buf) failed\n");
        goto cleanup;
    }
    strncpy(msg_buf, "done", DONE_MSG_LEN - 1);

    /* Only LOCAL_WRITE here. This buffer is the *source* of an
     * RDMA_WRITE, never a remote target, so it needs no REMOTE_* flag. */
    data_mr = ibv_reg_mr(pd, data_buf, BUF_LEN, IBV_ACCESS_LOCAL_WRITE);
    if (data_mr == NULL) {
        fprintf(stderr, "ibv_reg_mr(data): %s\n", strerror(errno));
        goto cleanup;
    }

    msg_mr = ibv_reg_mr(pd, msg_buf, DONE_MSG_LEN, IBV_ACCESS_LOCAL_WRITE);
    if (msg_mr == NULL) {
        fprintf(stderr, "ibv_reg_mr(msg): %s\n", strerror(errno));
        goto cleanup;
    }

    {
        struct ibv_qp_init_attr qp_attr;

        memset(&qp_attr, 0, sizeof(qp_attr));
        qp_attr.send_cq = cq;
        qp_attr.recv_cq = cq;
        qp_attr.qp_type = IBV_QPT_RC;
        qp_attr.cap.max_send_wr = 4;
        qp_attr.cap.max_recv_wr = 4;
        qp_attr.cap.max_send_sge = 1;
        qp_attr.cap.max_recv_sge = 1;

        if (rdma_create_qp(id, pd, &qp_attr) != 0) {
            fprintf(stderr, "rdma_create_qp: %s\n", strerror(errno));
            goto cleanup;
        }
    }

    {
        struct rdma_conn_param conn_param;

        memset(&conn_param, 0, sizeof(conn_param));
        conn_param.responder_resources = 1;
        conn_param.initiator_depth = 1;
        conn_param.retry_count = 7;
        conn_param.rnr_retry_count = 7;

        if (rdma_connect(id, &conn_param) != 0) {
            fprintf(stderr, "rdma_connect: %s\n", strerror(errno));
            goto cleanup;
        }
    }

    /* Pull the server's buffer address and rkey out of the ESTABLISHED
     * event's private data. This completes the rkey exchange: from here
     * on the client can address the server's memory directly. */
    if (wait_for_event(channel, RDMA_CM_EVENT_ESTABLISHED, NULL, &remote, sizeof(remote)) != 0) {
        goto cleanup;
    }

    if (remote.length < BUF_LEN) {
        fprintf(stderr, "client: server buffer too small (%u < %u)\n", remote.length, BUF_LEN);
        goto cleanup;
    }

    printf("client: connected, remote buffer at 0x%lx, rkey 0x%x\n",
           (unsigned long)remote.addr, remote.rkey);

    /* The one-sided write. This is the whole point of the demo: the
     * server's CPU does nothing while this completes. ibv_post_send with
     * opcode IBV_WR_RDMA_WRITE places data_buf's contents directly into
     * the server's registered memory at remote.addr, authorized by
     * remote.rkey. No request/response round trip, no remote receive. */
    {
        struct ibv_sge sge;
        struct ibv_send_wr wr;
        struct ibv_send_wr *bad_wr = NULL;
        struct ibv_wc wc;
        int n;

        memset(&sge, 0, sizeof(sge));
        sge.addr = (uintptr_t)data_buf;
        sge.length = BUF_LEN;
        sge.lkey = data_mr->lkey;

        memset(&wr, 0, sizeof(wr));
        wr.wr_id = 1;
        wr.sg_list = &sge;
        wr.num_sge = 1;
        wr.opcode = IBV_WR_RDMA_WRITE;
        wr.send_flags = IBV_SEND_SIGNALED;
        wr.wr.rdma.remote_addr = remote.addr;
        wr.wr.rdma.rkey = remote.rkey;

        if (ibv_post_send(id->qp, &wr, &bad_wr) != 0) {
            fprintf(stderr, "ibv_post_send(RDMA_WRITE): %s\n", strerror(errno));
            goto cleanup;
        }

        do {
            n = ibv_poll_cq(cq, 1, &wc);
        } while (n == 0);

        if (n < 0 || wc.status != IBV_WC_SUCCESS) {
            fprintf(stderr, "RDMA_WRITE completion failed: %s\n",
                    n < 0 ? "poll error" : ibv_wc_status_str(wc.status));
            goto cleanup;
        }
    }

    printf("client: RDMA_WRITE completed locally, sending done signal\n");

    /* A plain SEND, posted after the write on the same QP. RC ordering
     * guarantees the server's matching recv will not complete until the
     * write's data is already in place, so the server can treat the
     * recv's arrival as proof the write landed, with no polling of its
     * own memory and no CPU involvement in the transfer itself. */
    {
        struct ibv_sge sge;
        struct ibv_send_wr wr;
        struct ibv_send_wr *bad_wr = NULL;
        struct ibv_wc wc;
        int n;

        memset(&sge, 0, sizeof(sge));
        sge.addr = (uintptr_t)msg_buf;
        sge.length = DONE_MSG_LEN;
        sge.lkey = msg_mr->lkey;

        memset(&wr, 0, sizeof(wr));
        wr.wr_id = 2;
        wr.sg_list = &sge;
        wr.num_sge = 1;
        wr.opcode = IBV_WR_SEND;
        wr.send_flags = IBV_SEND_SIGNALED;

        if (ibv_post_send(id->qp, &wr, &bad_wr) != 0) {
            fprintf(stderr, "ibv_post_send(SEND): %s\n", strerror(errno));
            goto cleanup;
        }

        do {
            n = ibv_poll_cq(cq, 1, &wc);
        } while (n == 0);

        if (n < 0 || wc.status != IBV_WC_SUCCESS) {
            fprintf(stderr, "SEND completion failed: %s\n",
                    n < 0 ? "poll error" : ibv_wc_status_str(wc.status));
            goto cleanup;
        }
    }

    rdma_disconnect(id);
    {
        struct rdma_cm_id *dummy;

        if (wait_for_event(channel, RDMA_CM_EVENT_DISCONNECTED, &dummy, NULL, 0) != 0) {
            fprintf(stderr, "client: warning, did not observe a clean disconnect\n");
        }
    }

    rc = 0;

cleanup:
    if (msg_mr != NULL) {
        ibv_dereg_mr(msg_mr);
    }
    if (data_mr != NULL) {
        ibv_dereg_mr(data_mr);
    }
    free(msg_buf);
    free(data_buf);
    if (id != NULL && id->qp != NULL) {
        rdma_destroy_qp(id);
    }
    if (cq != NULL) {
        ibv_destroy_cq(cq);
    }
    if (pd != NULL) {
        ibv_dealloc_pd(pd);
    }
    if (res != NULL) {
        rdma_freeaddrinfo(res);
    }
    if (id != NULL) {
        rdma_destroy_id(id);
    }
    if (channel != NULL) {
        rdma_destroy_event_channel(channel);
    }
    return rc;
}

static void usage(const char *prog)
{
    fprintf(stderr, "usage:\n  %s server <bind-ip>\n  %s client <server-ip>\n", prog, prog);
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        usage(argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "server") == 0) {
        return run_server(argv[2]);
    }
    if (strcmp(argv[1], "client") == 0) {
        return run_client(argv[2]);
    }

    usage(argv[0]);
    return 1;
}
