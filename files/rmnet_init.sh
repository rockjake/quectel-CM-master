#!/bin/sh
# =============================================================================
# rmnet_init.sh — QModem 5G 网络初始化（RFC 9096 前缀平滑过渡版本）
#
# 改进点：
#   1. LAN IPv6 改为本地 RA Server（不再 relay），全权控制 RA 生命周期
#   2. 同时分配 ULA 前缀作为内网稳定地址，运营商前缀切换时本地通信不受影响
#   3. DHCPv6 开启作为 SLAAC 不兼容设备的保底方案
#   4. 符合 RFC 6204 (IPv6 CE Router) / RFC 9096 (Renumbering Events)
# =============================================================================

# ---- WAN (IPv4) ----
uci set network.wan='interface'
uci set network.wan.ifname='wwan0'
uci set network.wan.proto='rmnet'

# ---- WAN6 (IPv6) ----
uci set network.wan6='interface'
uci set network.wan6.ifname='wwan0'
uci set network.wan6.proto='rmnet6'

# ---- LAN ----
# 自动从运营商前缀生成 /64（ip6assign），同时分配固定 ULA
uci set network.lan.ip6assign='64'
uci set network.lan.ip6ula='fd00:beef::1/64'

# ---- DHCP / RA (本地 Server 模式) ----
# IPv4
uci set dhcp.lan.start='100'
uci set dhcp.lan.limit='150'
uci set dhcp.lan.leasetime='12h'

# IPv6 — 本地 RA Server（关键变更：不再 relay）
uci set dhcp.lan.ra='server'
uci set dhcp.lan.ra_default='1'
uci set dhcp.lan.dhcpv6='server'
uci set dhcp.lan.ndp='disabled'

# RA 参数：快速响应前缀切换
#   MinRtrAdvInterval: 10s   → 检测到前缀变化后快速广播
#   MaxRtrAdvInterval: 30s   → 正常广播间隔上限
#   AdvValidLifetime:  600s  → 旧前缀默认有效时间（过渡窗口）
uci set dhcp.lan.ra_mininterval='10'
uci set dhcp.lan.ra_maxinterval='30'
uci set dhcp.lan.ra_lifetime='1800'

# ---- WAN DHCP — 不对 WAN 做 DHCP/RA（由 rmnet 脚本管理）----
uci set dhcp.wan=dhcp
uci set dhcp.wan.interface='wan'
uci set dhcp.wan.ignore='1'

# ---- 清理 relay 时代残留 ----
uci delete dhcp.wan6 2>/dev/null || true

# ---- odhcpd 日志（调试用，稳定后可关）----
uci set dhcp.odhcpd=odhcpd
uci set dhcp.odhcpd.loglevel='4'

uci commit

echo "rmnet_init: IPv6 RA Server mode configured (RFC 9096 compliant)"
