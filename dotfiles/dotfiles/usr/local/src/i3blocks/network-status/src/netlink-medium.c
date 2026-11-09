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
#include "netlink-utils.h"
#include "network-quality-probe.h"

#include "netlink-medium.h"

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

/**************************************
 * Cable interfaces
 *************************************/

#define CABLE_STATUS_UP (1)
#define CABLE_STATUS_DOWN (0)

static int append_cable_quality_msg(struct nl_msg* resp_msg, void* arg) {
    struct netlink_attrs resp_attrs = netlink_attrs_genl_new(resp_msg);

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
        return NL_STOP;
    }

    uint32_t index = netlink_attrs_find_u32_attr(
        &resp_header,
        ETHTOOL_A_HEADER_DEV_INDEX
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("ethtool header has no device index attribute");
        return NL_STOP;
    }

    #ifdef DEBUG
    const char* name = netlink_attrs_find_string_attr(
        &resp_header,
        ETHTOOL_A_HEADER_DEV_NAME
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("ethtool header has no device name attribute");
        return NL_STOP;
    }
    printf("Detected cable interface: %s (#%d)\n", name, index);
    #endif

    struct quality_msgs_ctx* ctx = (struct quality_msgs_ctx*)arg;
    struct nl_msg* status_msg = create_genl_msg(
        ctx->netlink_family_id,
        NLM_F_REQUEST,
        ETHTOOL_MSG_LINKSTATE_GET
    );
    if (has_exception()) {
        return NL_STOP;
    }

    struct nlattr* status_header = nla_nest_start(
        status_msg,
        ETHTOOL_A_LINKSTATE_HEADER
    );
    if (status_header == NULL) {
        SET_EXCEPTION(NLE_NOMEM, "error when creating nested header nl_attr");
        goto catch;
    }

    set_exception_err(
        nla_put_u32(status_msg, ETHTOOL_A_HEADER_DEV_INDEX, index)
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("error when setting interface index");
        goto catch;
    }

    nla_nest_end(status_msg, status_header);

    quality_msgs_ctx_add_msg(ctx, status_msg);
    if (has_exception()) {
        goto catch;
    }

    return NL_OK;

catch:
    nlmsg_free(status_msg);
    return NL_STOP;
}

static int aggr_cable_quality(struct nl_msg* resp_msg, void* arg) {
    struct netlink_attrs resp_attrs = netlink_attrs_genl_new(resp_msg);

    uint8_t is_interface_up = netlink_attrs_find_u8_attr(
        &resp_attrs,
        ETHTOOL_A_LINKSTATE_LINK
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("ethtool nl_msg has no link attribute");
        return NL_STOP;
    }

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
        return NL_STOP;
    }

    const char* name = netlink_attrs_find_string_attr(
        &resp_header,
        ETHTOOL_A_HEADER_DEV_NAME
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("ethtool header has no device name attribute");
        return NL_STOP;
    }
    printf("Cable interface %s is up: %d\n", name, is_interface_up);
    #endif

    /*
     * We only track whether the cabled interface is up, rather than the actual
     * connection quality (e.g. data transfer speed). I deem it good enough at
     * the time of writing.
     * Hence, as long as one cabled interface is up, the aggregated status is
     * set to up.
     */
    int8_t* cable_status = (int8_t*)arg;
    if (is_interface_up) {
        // This is equivalent to *cable_status ||= CABLE_STATUS_UP;
        *cable_status = CABLE_STATUS_UP;
    }

    return NL_OK;
}

static enum connection_quality quantize_cable_quality(int8_t quality) {
    return quality == CABLE_STATUS_UP
        ? CONNECTION_QUALITY_HIGH
        : CONNECTION_QUALITY_INACTIVE;
}

const struct netlink_network_medium netlink_cable = {
    .netlink_family_name = ETHTOOL_GENL_NAME,
    .get_interfaces_cmd = ETHTOOL_MSG_LINKMODES_GET,
    .append_quality_msg = append_cable_quality_msg,
    .initial_quality = CABLE_STATUS_DOWN,
    .aggr_quality = aggr_cable_quality,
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

static int append_wireless_quality_msg(struct nl_msg* resp_msg, void* arg) {
    struct netlink_attrs attrs = netlink_attrs_genl_new(resp_msg);

    uint32_t type = netlink_attrs_find_u32_attr(&attrs, NL80211_ATTR_IFTYPE);
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 nl_msg has no interface type attribute");
        return NL_STOP;
    }
    if (type != NL80211_IFTYPE_STATION) {
        return NL_SKIP;
    }

    uint32_t index = netlink_attrs_find_u32_attr(&attrs, NL80211_ATTR_IFINDEX);
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 nl_msg has no interface index attribute");
        return NL_STOP;
    }

    #ifdef DEBUG
    const char* name = netlink_attrs_find_string_attr(
        &attrs,
        NL80211_ATTR_IFNAME
    );
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 nl_msg has no interface name attribute");
        return NL_STOP;
    }
    printf("Detected wireless interface: %s (#%d)\n", name, index);
    #endif

    struct quality_msgs_ctx* ctx = (struct quality_msgs_ctx*)arg;
    struct nl_msg* status_msg = create_genl_msg(
        ctx->netlink_family_id,
        NLM_F_DUMP,
        NL80211_CMD_GET_STATION
    );
    if (has_exception()) {
        return NL_STOP;
    }

    set_exception_err(nla_put_u32(status_msg, NL80211_ATTR_IFINDEX, index));
    if (has_exception()) {
        SET_EXCEPTION_MSG("error while setting interface name");
        goto catch;
    }

    quality_msgs_ctx_add_msg(ctx, status_msg);
    if (has_exception()) {
        goto catch;
    }

    return NL_OK;

catch:
    nlmsg_free(status_msg);
    return NL_STOP;
}

static int aggr_wireless_quality(struct nl_msg* resp_msg, void* arg) {
    struct netlink_attrs attrs = netlink_attrs_genl_new(resp_msg);

    struct netlink_attrs sta_info_attrs = netlink_attrs_find_nested_attr(
        &attrs, NL80211_ATTR_STA_INFO);
    if (has_exception()) {
        SET_EXCEPTION_MSG(
            get_exception_err() == NLE_MISSING_ATTR
                ? "nl80211 nl_msg has no sta-info attribute"
                : "nl80211 nl_msg sta-info attribute is not nested"
        );
        return NL_STOP;
    }

    int8_t signal_dbm = (int8_t) netlink_attrs_find_u8_attr(
        &sta_info_attrs, NL80211_STA_INFO_SIGNAL);
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 sta-info has no signal attribute");
        return NL_STOP;
    }

    #ifdef DEBUG
    uint32_t index = netlink_attrs_find_u32_attr(&attrs, NL80211_ATTR_IFINDEX);
    if (has_exception()) {
        SET_EXCEPTION_MSG("nl80211 nl_msg has no interface index attribute");
        return NL_STOP;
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

    return NL_OK;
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
    .get_interfaces_cmd = NL80211_CMD_GET_INTERFACE,
    .append_quality_msg = append_wireless_quality_msg,
    /*
     * This can prevent lower Wi-Fi signal strengths from being taken into
     * account. However, anything below this strength is mapped to "inactive
     * quality", so it doesn't actually matter.
     */
    .initial_quality = WIRELESS_SIGNAL_DEAD - 1,
    .aggr_quality = aggr_wireless_quality,
    .quantize_quality = quantize_wireless_quality
};
