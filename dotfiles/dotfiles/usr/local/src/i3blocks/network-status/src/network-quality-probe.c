#include <assert.h>
#include <netlink/errno.h>
#include <netlink/genl/ctrl.h>
#include <netlink/genl/genl.h>
#include <netlink/socket.h>

#include "exception.h"
#include "netlink-runtime.h"
#include "netlink-medium.h"

#include "network-quality-probe.h"

network_quality_probe network_quality_probe_new() {
    struct nl_sock* socket = nl_socket_alloc();
    if (socket == NULL) {
        SET_EXCEPTION(NLE_NOMEM, "error when creating netlink socket");
        return NULL;
    }

    set_exception_err(genl_connect(socket));
    if (has_exception()) {
        SET_EXCEPTION_MSG("error when connecting netlink socket");
        nl_socket_free(socket);
        return NULL;
    }

    return socket;
}

void network_quality_probe_close(network_quality_probe this) {
    nl_socket_free(this);
}

enum connection_quality network_quality_probe_probe_medium(
    network_quality_probe socket,
    enum network_medium medium
) {
    const struct netlink_network_medium* netlink_medium = NULL;
    switch (medium) {
        case NETWORK_MEDIUM_CABLE:
            netlink_medium = &netlink_cable;
            break;

        case NETWORK_MEDIUM_WIRELESS:
            netlink_medium = &netlink_wireless;
            break;

        default:
            assert(0);
    }

    int nl_family_id = genl_ctrl_resolve(
        socket,
        netlink_medium->netlink_family_name
    );
    if (nl_family_id < 1) {
        SET_EXCEPTION(nl_family_id, "error when resolving family driver");
        return CONNECTION_QUALITY_INACTIVE;
    }

    int8_t quality = netlink_medium->initial_quality;
    struct netlink_call first_call = netlink_medium->bootstrap_netlink_call(
        nl_family_id,
        &quality
    );
    if (has_exception()) {
        return CONNECTION_QUALITY_INACTIVE;
    }

    call_netlink(socket, &first_call);
    if (has_exception()) {
        return CONNECTION_QUALITY_INACTIVE;
    }
    return netlink_medium->quantize_quality(quality);
}
