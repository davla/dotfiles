#include <linux/netlink.h>
#include <netlink/errno.h>
#include <netlink/handlers.h>
#include <netlink/msg.h>
#include <netlink/netlink.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "exception.h"

#include "netlink-runtime.h"

/**************************************
 * Netlink helper functions
 *************************************/

static int netlink_msg_completed(struct nl_msg* msg, void* arg) {
    uint8_t* completed = (uint8_t*)arg;
    *completed = 1;
    return NL_OK;
}

static void send_netlink_msg(
    struct nl_sock* socket,
    struct nl_msg* msg,
    nl_recvmsg_msg_cb_t callback,
    void* callback_args
) {
    struct nl_cb* cb = nl_cb_alloc(NL_CB_DEFAULT);
    if (cb == NULL) {
        SET_EXCEPTION(NLE_NOMEM, "error when creating nl_cb");
        return;
    }

    set_exception_err(
        nl_cb_set(cb, NL_CB_VALID, NL_CB_CUSTOM, callback, callback_args)
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("error when setting callback");
        goto catch;
    }

    enum nl_cb_type completion_cb_type =
        nlmsg_hdr(msg)->nlmsg_flags & NLM_F_DUMP
            ? NL_CB_FINISH
            : NL_CB_ACK;
    uint8_t completed = 0;
    set_exception_err(
        nl_cb_set(cb, completion_cb_type, NL_CB_CUSTOM, netlink_msg_completed,
            &completed)
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("error when setting completion callback");
        goto catch;
    }

    int sent_bytes = nl_send_auto(socket, msg);
    if (sent_bytes == 0) {
        SET_EXCEPTION(NLE_FAILURE, "error when sending nl_msg: no bytes sent");
        goto catch;
    }
    if (sent_bytes < 1) {
        SET_EXCEPTION_MSG("error when sending nl_msg");
        goto catch;
    }

    do {
        /*
         * Save the error code in a temporary variable, rather than straight
         * into set_exception_err, to avoid overwriting exceptions set by the
         * Netlink callback (called upon message reception by nl_recvmsgs).
         */
        int recv_err = nl_recvmsgs(socket, cb);
        // Check for potential exceptions set by the Netlink callback
        if (has_exception()) {
            goto catch;
        }
        set_exception_err(recv_err);
        if (has_exception()) {
            SET_EXCEPTION_MSG("error when receiving responses");
            goto catch;
        }
    } while (!completed);

catch:
    nl_cb_put(cb);
}

/**************************************
 * Netlink runtime
 *************************************/

const struct netlink_call NO_NETLINK_CALL = {
    .msg = NULL,
    .callback = NULL,
    .callback_arg = NULL
};

static uint8_t is_no_netlink_call(const struct netlink_call* this) {
    return memcmp(this, &NO_NETLINK_CALL, sizeof(struct netlink_call)) == 0;
}

struct netlink_call_node {
    struct netlink_call item;
    struct netlink_call_node* next;
};

struct netlink_call_queue {
    struct netlink_call_node* head;
    struct netlink_call_node** last;
};

static void netlink_call_queue_init(struct netlink_call_queue* this) {
    this->head = NULL;
    this->last = &(this->head);
}

static void netlink_call_queue_free(struct netlink_call_queue* this) {
    struct netlink_call_node* curr = this->head;
    while (curr != NULL) {
        struct netlink_call_node* tmp = curr->next;
        nlmsg_free(curr->item.msg);
        free(curr);
        curr = tmp;
    }
    this->head = NULL;
    this->last = NULL;
}

static struct netlink_call* netlink_call_queue_peek(
    struct netlink_call_queue* this
) {
    return this->head == NULL ? NULL : &(this->head->item);
}

static void netlink_call_queue_enqueue(
    struct netlink_call_queue* this,
    struct netlink_call* call
) {
    #define SIZE (sizeof(struct netlink_call_node))
    struct netlink_call_node* node = (struct netlink_call_node*) malloc(SIZE);
    if (node == NULL) {
        set_exception_errno();
        SET_EXCEPTION_MSG("error when allocating netlink_call_node");
        return;
    }

    node->item = *call;
    node->next = NULL;

    *(this->last) = node;
    this->last = &(node->next);
}

static void netlink_call_queue_dequeue(struct netlink_call_queue* this) {
    if (this->head == NULL) {
        SET_EXCEPTION(NLE_FAILURE, "netlink_call_queue is empty");
        return;
    }

    struct netlink_call_node* first = this->head;
    this->head = first->next;
    if (this->head == NULL) {
        this->last = &this->head;
    }
    nlmsg_free(first->item.msg);
    free(first);
}

static int recv_netlink_call(struct nl_msg* resp_msg, void* arg) {
    struct netlink_call_queue* call_queue = (struct netlink_call_queue*)arg;
    struct netlink_call* curr_call = netlink_call_queue_peek(call_queue);
    if (curr_call == NULL) {
        SET_EXCEPTION(NLE_FAILURE, "netlink_call_queue is empty");
        return NL_STOP;
    }

    struct netlink_call next_call = curr_call->callback(
        resp_msg,
        curr_call->callback_arg
    );
    if (has_exception()) {
        return NL_STOP;
    }
    if (is_no_netlink_call(&next_call)) {
        return NL_SKIP;
    }

    netlink_call_queue_enqueue(call_queue, &next_call);
    if (has_exception()) {
        return NL_STOP;
    }

    return NL_OK;
}

void call_netlink(struct nl_sock* socket, struct netlink_call* call) {
    struct netlink_call_queue call_queue;
    netlink_call_queue_init(&call_queue);

    netlink_call_queue_enqueue(&call_queue, call);
    if (has_exception()) {
        goto cleanup;
    }

    while ((call = netlink_call_queue_peek(&call_queue)) != NULL) {
        send_netlink_msg(socket, call->msg, recv_netlink_call, &call_queue);
        if (has_exception()) {
            goto cleanup;
        }

        netlink_call_queue_dequeue(&call_queue);
        if (has_exception()) {
            goto cleanup;
        }
    }

    goto cleanup;

cleanup:
    netlink_call_queue_free(&call_queue);
}