#ifndef NETWORK_QUALITY_PROBE_H
#define NETWORK_QUALITY_PROBE_H

#include <netlink/handlers.h>
#include <stdint.h>

/*
 * TODO: reword
 * nl_sock is needed in network_probe_get_medium_status.
 * It's less performant if we recreate it internally.
 * It can't be a static, as it needs to be freed.
 * basically a 0-cost abstraction, I'd have network_probe_new anyway.
 */
typedef struct nl_sock* network_quality_probe;

enum network_medium {
    NETWORK_MEDIUM_CABLE,
    NETWORK_MEDIUM_WIRELESS,
};

enum connection_quality {
    CONNECTION_QUALITY_INACTIVE,
    CONNECTION_QUALITY_LOW,
    CONNECTION_QUALITY_MEDIUM,
    CONNECTION_QUALITY_HIGH,
};

network_quality_probe network_quality_probe_new();

void network_quality_probe_close(network_quality_probe this);

enum connection_quality network_quality_probe_probe_medium(
    network_quality_probe this,
    enum network_medium medium
);

#endif
