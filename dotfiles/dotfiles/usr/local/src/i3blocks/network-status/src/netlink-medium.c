#include <linux/ethtool_netlink.h>
#include <linux/genetlink.h>
#include <linux/nl80211.h>
#include <netlink/attr.h>
#include <netlink/errno.h>
#include <netlink/genl/genl.h>
#include <netlink/handlers.h>
#include <netlink/msg.h>
#include <netlink/netlink.h>
#include <stdint.h>

#ifdef DEBUG
#include <stdio.h>
#endif

#include "exception.h"
#include "netlink-runtime.h"
#include "network-quality-probe.h"

#include "netlink-medium.h"

/**************************************
 * Netlink helper functions
 *************************************/

struct nl_msg* create_genl_msg(
    int nl_family_id,
    int nl_msg_flags,
    uint8_t nl_cmd
) {
    struct nl_msg* msg = nlmsg_alloc();
    if (msg == NULL) {
        SET_EXCEPTION(NLE_NOMEM, "error when allocating nl_mgs");
        return NULL;
    }

    void* msg_header = genlmsg_put(msg, NL_AUTO_PORT, NL_AUTO_SEQ,
        nl_family_id, 0, nl_msg_flags, nl_cmd, 0);
    if (msg_header == NULL) {
        SET_EXCEPTION(NLE_MSG_TOOSHORT, "error when setting nl_msg header");
        nlmsg_free(msg);
        return NULL;
    }

    return msg;
}

/**************************************
 * netlink_attrs
 *************************************/

struct netlink_attrs {
    struct nlattr* attrs;
    int len;
};

static struct netlink_attrs netlink_attrs_genl_new(struct nl_msg* msg) {
    struct genlmsghdr* msg_header = nlmsg_data(nlmsg_hdr(msg));
    return (struct netlink_attrs) {
        .attrs = genlmsg_attrdata(msg_header, 0),
        .len = genlmsg_attrlen(msg_header, 0),
    };
}

static struct netlink_attrs netlink_attrs_find_nested_attr(
    const struct netlink_attrs* this,
    int attr_type
) {
    struct nlattr* attr = nla_find(this -> attrs, this -> len, attr_type);
    if (attr == NULL) {
        set_exception_err(NLE_MISSING_ATTR);
        return (struct netlink_attrs) {};
    }
    if (!nla_is_nested(attr)) {
        set_exception_err(NLE_FAILURE);
        return (struct netlink_attrs) {};
    }

    return (struct netlink_attrs) {
        .attrs = (struct nlattr*) nla_data(attr),
        .len = nla_len(attr),
    };
}

#ifdef DEBUG
static const char* netlink_attrs_find_string_attr(
    const struct netlink_attrs* this,
    int attr_type
) {
    struct nlattr* attr = nla_find(this -> attrs, this -> len, attr_type);
    if (attr == NULL) {
        set_exception_err(NLE_MISSING_ATTR);
        return NULL;
    }
    return nla_get_string(attr);
}
#endif

static uint8_t netlink_attrs_find_u8_attr(
    const struct netlink_attrs* this,
    int attr_type
) {
    struct nlattr* attr = nla_find(this -> attrs, this -> len, attr_type);
    if (attr == NULL) {
        set_exception_err(NLE_MISSING_ATTR);
        return 0;
    }
    return nla_get_u8(attr);
}

static uint32_t netlink_attrs_find_u32_attr(
    const struct netlink_attrs* this,
    int attr_type
) {
    struct nlattr* attr = nla_find(this -> attrs, this -> len, attr_type);
    if (attr == NULL) {
        set_exception_err(NLE_MISSING_ATTR);
        return 0;
    }
    return nla_get_u32(attr);
}

static uint8_t netlink_attrs_has_attr(
    const struct netlink_attrs* this,
    int attr_type
) {
    return nla_find(this -> attrs, this -> len, attr_type) != NULL;
}

/**************************************
 * Cable interfaces
 *************************************/

#define CABLE_STATUS_UP (1)
#define CABLE_STATUS_DOWN (0)

static struct netlink_call aggr_cable_up(struct nl_msg* resp_msg, void* arg) {
    struct netlink_attrs resp_attrs = netlink_attrs_genl_new(resp_msg);

    #ifdef DEBUG
    struct netlink_attrs resp_header = netlink_attrs_find_nested_attr(
        &resp_attrs,
        ETHTOOL_A_LINKMODES_HEADER
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG(
            get_exception_err() == NLE_MISSING_ATTR
                ? "ethtool nl_msg has no header attribute"
                : "ethtool nl_msg header attribute is not nested"
        );
        return NO_NETLINK_CALL;
    }

    uint32_t index = netlink_attrs_find_u32_attr(
        &resp_header,
        ETHTOOL_A_HEADER_DEV_INDEX
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("ethtool header has no device index attribute");
        return NO_NETLINK_CALL;
    }

    const char* name = netlink_attrs_find_string_attr(
        &resp_header,
        ETHTOOL_A_HEADER_DEV_NAME
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("ethtool header has no device name attribute");
        return NO_NETLINK_CALL;
    }

    uint8_t is_up = netlink_attrs_has_attr(
        &resp_attrs,
        ETHTOOL_A_LINKMODES_PEER
    );
    printf(
        "Detected cable interface: %s (#%d) - %s\n",
        name,
        index,
        is_up ? "up" : "down"
    );
    #endif

    /*
     * No peer link mode implies that there is no peer at all, which in turn
     * entails that the interface is not up.
     * This also filters out virtual interfaces, such as tun interfaces created
     * by VPNs, regardless of whether they are up, since they never have a peer
     * link mode.
     *
     * We only track whether the cabled interface is up, rather than the actual
     * connection quality (e.g. data transfer speed). I deem it good enough at
     * the time of writing.
     * Hence, as long as one cabled interface is up, the aggregated status is
     * set to up.
     */
    if (netlink_attrs_has_attr(&resp_attrs, ETHTOOL_A_LINKMODES_PEER)) {
        int8_t* status = (int8_t*)arg;
        // This is equivalent to *status ||= CABLE_STATUS_UP;
        *status = CABLE_STATUS_UP;
    }

    return NO_NETLINK_CALL;
}

static struct netlink_call bootstrap_netlink_cable_call(
    int netlink_family_id,
    int8_t* quality
) {
    struct nl_msg* msg = create_genl_msg(
        netlink_family_id,
        NLM_F_DUMP,
        ETHTOOL_MSG_LINKMODES_GET
    );
    if (has_exception()) {
        return (struct netlink_call) {};
    }

    return (struct netlink_call) {
        .msg = msg,
        .callback = aggr_cable_up,
        .callback_arg = quality,
    };
}

static enum connection_quality quantize_cable_quality(int8_t quality) {
    return quality == CABLE_STATUS_UP
        ? CONNECTION_QUALITY_HIGH
        : CONNECTION_QUALITY_INACTIVE;
}

const struct netlink_network_medium netlink_cable = {
    .netlink_family_name = ETHTOOL_GENL_NAME,
    .bootstrap_netlink_call = bootstrap_netlink_cable_call,
    .initial_quality = CABLE_STATUS_DOWN,
    .quantize_quality = quantize_cable_quality,
};

/**************************************
 * Wireless interfaces
 *************************************/

// Just the usual thresholds for for Wi-Fi signal strength in dBm
#define WIRELESS_SIGNAL_GOOD (-30)
#define WIRELESS_SIGNAL_MEDIUM (-50)
#define WIRELESS_SIGNAL_BAD (-70)
#define WIRELESS_SIGNAL_DEAD (-90)

static struct netlink_call aggr_wireless_dbm(
    struct nl_msg* resp_msg,
    void* arg
) {
    struct netlink_attrs attrs = netlink_attrs_genl_new(resp_msg);

    struct netlink_attrs sta_info_attrs = netlink_attrs_find_nested_attr(
        &attrs, NL80211_ATTR_STA_INFO);
    if (has_exception()) {
        SET_EXCEPTION_MSG(
            get_exception_err() == NLE_MISSING_ATTR
                ? "nl80211 nl_msg has no sta-info attribute"
                : "nl80211 nl_msg sta-info attribute is not nested"
        );
        return NO_NETLINK_CALL;
    }

    int8_t signal_dbm = (int8_t) netlink_attrs_find_u8_attr(
        &sta_info_attrs, NL80211_STA_INFO_SIGNAL);
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 sta-info has no signal attribute");
        return NO_NETLINK_CALL;
    }

    #ifdef DEBUG
    uint32_t index = netlink_attrs_find_u32_attr(&attrs, NL80211_ATTR_IFINDEX);
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 nl_msg has no interface index attribute");
        return NO_NETLINK_CALL;
    }
    printf("Wireless interface #%d has dBm: %d\n", index, signal_dbm);
    #endif

    int8_t* wireless_dmb = (int8_t*)arg;
    /*
     * I honestly don't know what makes sense as aggregation of Wi-Fi signal
     * strength from multiple interfaces. Since I only usually have one
     * available anyway, I probably will never know.
     * At the time of writing, the strongest signal is good enough.
     */
    if (signal_dbm > *wireless_dmb) {
        *wireless_dmb = signal_dbm;
    }

    return NO_NETLINK_CALL;
}

static struct netlink_call call_get_wireless_status(
    struct nl_msg* resp_msg,
    void* arg
) {
    struct netlink_attrs attrs = netlink_attrs_genl_new(resp_msg);

    uint32_t type = netlink_attrs_find_u32_attr(&attrs, NL80211_ATTR_IFTYPE);
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 nl_msg has no interface type attribute");
        return NO_NETLINK_CALL;
    }
    if (type != NL80211_IFTYPE_STATION) {
        return NO_NETLINK_CALL;
    }

    uint32_t index = netlink_attrs_find_u32_attr(&attrs, NL80211_ATTR_IFINDEX);
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 nl_msg has no interface index attribute");
        return NO_NETLINK_CALL;
    }

    #ifdef DEBUG
    const char* name = netlink_attrs_find_string_attr(
        &attrs,
        NL80211_ATTR_IFNAME
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 nl_msg has no interface name attribute");
        return NO_NETLINK_CALL;
    }
    printf("Detected wireless interface: %s (#%d)\n", name, index);
    #endif

    struct nl_msg* status_msg = create_genl_msg(
        nlmsg_hdr(resp_msg)->nlmsg_type,
        NLM_F_DUMP,
        NL80211_CMD_GET_STATION
    );
    if (has_exception()) {
        return NO_NETLINK_CALL;
    }

    set_exception_err(nla_put_u32(status_msg, NL80211_ATTR_IFINDEX, index));
    if (has_exception()) {
        SET_EXCEPTION_MSG("error while setting interface name");
        goto catch;
    }

    return (struct netlink_call) {
        .msg = status_msg,
        .callback = aggr_wireless_dbm,
        .callback_arg = arg
    };

catch:
    nlmsg_free(status_msg);
    return NO_NETLINK_CALL;
}

static struct netlink_call bootstrap_netlink_wireless_call(
    int netlink_family_id,
    int8_t* quality
) {
    struct nl_msg* msg = create_genl_msg(
        netlink_family_id,
        NLM_F_DUMP,
        NL80211_CMD_GET_INTERFACE
    );
    if (has_exception()) {
        return (struct netlink_call) {};
    }

    return (struct netlink_call) {
        .msg = msg,
        .callback = call_get_wireless_status,
        .callback_arg = quality
    };
}

static enum connection_quality quantize_wireless_quality(int8_t quality) {
    if (quality >= WIRELESS_SIGNAL_MEDIUM) {
        return CONNECTION_QUALITY_HIGH;
    }
    if (quality >= WIRELESS_SIGNAL_BAD) {
        return CONNECTION_QUALITY_MEDIUM;
    }
    if (quality >= WIRELESS_SIGNAL_DEAD) {
        return CONNECTION_QUALITY_LOW;
    }
    return CONNECTION_QUALITY_INACTIVE;
}

const struct netlink_network_medium netlink_wireless = {
    .netlink_family_name = NL80211_GENL_NAME,
    .bootstrap_netlink_call = bootstrap_netlink_wireless_call,
    /*
     * This can prevent lower Wi-Fi signal strengths from being taken into
     * account. However, anything below this strength is mapped to "inactive
     * quality", so it doesn't actually matter.
     */
    .initial_quality = WIRELESS_SIGNAL_DEAD - 1,
    .quantize_quality = quantize_wireless_quality
};
