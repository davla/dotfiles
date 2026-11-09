#ifndef NETLINK_UTILS_H
#define NETLINK_UTILS_H

#include <netlink/msg.h>

struct nl_msg* create_genl_msg(
    int nl_family_id,
    int nl_msg_flags,
    uint8_t nl_cmd
);

struct nl_msg_list_node {
    struct nl_msg* msg;
    struct nl_msg_list_node* next;
};

/**
 * The context necessary to the netlink callback in
 * netlink_network_medium.append_quality_msg to perform its job, that is the
 * actual type pointed to by the callback's (void*) argument.
 * Analogous to lambda expression captures.
 */
struct quality_msgs_ctx {
    int netlink_family_id;
    /*
     * This is only here for logical consistency, as it's never used within
     * the data structure internals (beside init/alloc).
     */
    struct nl_msg_list_node* msgs;
    struct nl_msg_list_node** last_msg;
};

void quality_msgs_ctx_init(
    struct quality_msgs_ctx* this,
    int netlink_family_id
);
void quality_msgs_ctx_free(struct quality_msgs_ctx* this);
void quality_msgs_ctx_add_msg(
    struct quality_msgs_ctx* this,
    struct nl_msg* msg
);

#endif