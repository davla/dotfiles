#ifndef NETLINK_MEDIUM_H
#define NETLINK_MEDIUM_H

#include <stdint.h>

#include "netlink-runtime.h"

#include "network-quality-probe.h"

struct netlink_network_medium {
    const char* netlink_family_name;
    struct netlink_call (*bootstrap_netlink_call)(
        int netlink_family_id,
        int8_t* quality
    );
    int8_t initial_quality;
    enum connection_quality (*quantize_quality)(int8_t quality);
};

extern const struct netlink_network_medium netlink_cable;
extern const struct netlink_network_medium netlink_wireless;

#endif
