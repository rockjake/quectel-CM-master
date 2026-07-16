#!/bin/sh
# =============================================================================
# rmnet.sh — IPv4 协议注册（向 netifd 注册 rmnet 协议）
# =============================================================================

. /lib/functions.sh
. /lib/functions/network.sh
. ../netifd-proto.sh
init_proto "$@"

proto_rmnet_setup() {
    local cfg="$1"
    local iface="$2"

    logger "rmnet: setup started cfg=$cfg iface=$iface"
    /lib/netifd/rmnet.script renew "$cfg" "$iface"
    logger "rmnet: setup completed"
}

proto_rmnet_teardown() {
    local cfg="$1"
    logger "rmnet: teardown cfg=$cfg"
}

proto_rmnet_init_config() {
    available=1
}

add_protocol rmnet
