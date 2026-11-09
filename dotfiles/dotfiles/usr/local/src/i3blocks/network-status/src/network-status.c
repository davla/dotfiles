#include <stdint.h>
#include <stdio.h>

#include "exception.h"
#include "network-quality-probe.h"

#if defined(CABLE_LABEL) && defined(WIRELESS_LABEL)
    #define CONNECTION_COUNT (2)
#elif defined(CABLE_LABEL) || defined(WIRELESS_LABEL)
    #define CONNECTION_COUNT (1)
#else
    #error "Neither CABLE_LABEL nor WIRELESS_LABEL is defined, no output will ever be printed"
#endif

struct network_connection {
    const char* label;
    enum connection_quality quality;
};

static const char* connection_quality_color[] = {
    [CONNECTION_QUALITY_INACTIVE] = INACTIVE_CONNECTION_COLOR,
    [CONNECTION_QUALITY_LOW] = LOW_CONNECTION_QUALITY_COLOR,
    [CONNECTION_QUALITY_MEDIUM] = MEDIUM_CONNECTION_QUALITY_COLOR,
    [CONNECTION_QUALITY_HIGH] = HIGH_CONNECTION_QUALITY_COLOR,
};

void populate_connection_quality(
    struct network_connection* connections,
    network_quality_probe probe
) {
    int idx = 0;

    #ifdef CABLE_LABEL

    connections[idx].label = CABLE_LABEL;
    connections[idx].quality = network_quality_probe_probe_medium(
        probe,
        NETWORK_MEDIUM_CABLE
    );
    if (has_exception()) {
        return;
    }
    idx += 1;

    #endif

    #ifdef WIRELESS_LABEL

    connections[idx].label = WIRELESS_LABEL;
    connections[idx].quality = network_quality_probe_probe_medium(
        probe,
        NETWORK_MEDIUM_WIRELESS
    );
    if (has_exception()) {
        return;
    }
    idx += 1;

    #endif
}

void print_indicators(
    struct network_connection* first,
    struct network_connection* last
) {
    /*
     * There is a bug in swaybar that prevents font size from being applied
     * if no other text has been output. Therefore, we print an almost
     * invisible space.
     */
    #ifdef SWAYBAR
    printf("<span size='0.001pt'> </span>");
    #endif

    for (
        struct network_connection* curr = first;
        curr != last;
        curr += 1
    ) {
        #ifdef LABEL_SEPARATOR
        if (curr != first) {
            printf(LABEL_SEPARATOR);
        }
        #endif
        printf(
            "<span %s foreground='%s'>%s</span>",
            PANGO_PROPS,
            connection_quality_color[curr->quality],
            curr->label
        );
    }
    printf("\n");
}

int main() {
    int res = 0;

    network_quality_probe probe = network_quality_probe_new();
    if (has_exception()) {
        goto catch;
    }

    struct network_connection connections[CONNECTION_COUNT];
    populate_connection_quality(connections, probe);
    if (has_exception()) {
        goto catch;
    }

    print_indicators(connections, connections + CONNECTION_COUNT);

    goto cleanup;

catch:
    res = 1;
    print_exception();

cleanup:
    network_quality_probe_close(probe);
    return res;
}
