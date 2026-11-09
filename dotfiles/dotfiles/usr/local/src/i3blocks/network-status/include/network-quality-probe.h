#ifndef NETWORK_QUALITY_PROBE_H
#define NETWORK_QUALITY_PROBE_H

#include <netlink/handlers.h>
#include <stdint.h>

/*
 * This is a zero-cost abstraction over using nl_sock directly in main.
 *
 * Another way to hide nl_sock from main could be to manage it internally in
 * network_quality_probe_probe_medium. However, that is not the best
 * performance-wise, as it would imply creating and disposing of the nl_sock in
 * each invocation. In fact, a static instance would need deallocation at
 * the end of main, thus defeating the initial goal.
 * As a result, I chose to create the nl_sock separately and pass it into
 * network_quality_probe_probe_medium as an argument, which led to this
 * harmless type alias.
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
