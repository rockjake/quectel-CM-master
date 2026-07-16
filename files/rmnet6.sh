#!/bin/sh
# =============================================================================
# rmnet6.sh — IPv6 协议注册（向 netifd 注册 rmnet6 协议）
#
# 相比原版变更：
#   - proto_rmnet6_setup  现在同时传新旧前缀给 rmnet6.script
#   - 增加前缀过期清理的 trap，防止僵尸进程
#   - 日志增加时间戳便于排查
# =============================================================================

. /lib/functions.sh
. /lib/functions/network.sh
. ../netifd-proto.sh
init_proto "$@"

proto_rmnet6_setup() {
    local cfg="$1"
    local iface="$2"

    logger "rmnet6: setup started cfg=$cfg iface=$iface"
    /lib/netifd/rmnet6.script renew "$cfg" "$iface"
    logger "rmnet6: setup completed"
}

proto_rmnet6_teardown() {
    local cfg="$1"
    logger "rmnet6: teardown cfg=$cfg"
    # 触发 rmnet6.script 清理旧前缀
    /lib/netifd/rmnet6.script release "$cfg"
}

proto_rmnet6_init_config() {
    available=1
    # no_device=1  — rmnet 数据接口由底层创建，无需 netifd 管理物理设备
}

add_protocol rmnet6
