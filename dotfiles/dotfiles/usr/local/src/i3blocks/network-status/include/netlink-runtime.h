#ifndef NETLINK_RUNTIME_H
#define NETLINK_RUNTIME_H

#include <netlink/handlers.h>
#include <netlink/msg.h>

struct netlink_call {
    struct nl_msg* msg;
    struct netlink_call (*callback)(struct nl_msg* resp_msg, void* arg);
    void* callback_arg;
};

extern const struct netlink_call NO_NETLINK_CALL;

void call_netlink(struct nl_sock* socket, struct netlink_call* call);

#endif