include $(TOPDIR)/rules.mk

PKG_NAME:=quectel-cm-5g-m
PKG_VERSION:=1.6.8
PKG_RELEASE:=1

PKG_LICENSE:=Proprietary
PKG_LICENSE_FILES:=NOTICE

include $(INCLUDE_DIR)/package.mk

define Package/$(PKG_NAME)
  SECTION:=net
  CATEGORY:=Network
  SUBMENU:=WWAN
  DEPENDS:=+libpthread
  TITLE:=Quectel 5G connection manager with metric support
endef

define Package/$(PKG_NAME)/description
  Quectel Connect Manager 1.6.8 with rmnet IPv4/IPv6 netifd protocol
  helpers.
endef

TARGET_CFLAGS += -Wall -Wextra
TARGET_LDFLAGS += -lpthread -ldl -lrt

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
endef

define Build/Compile
	$(MAKE) -C $(PKG_BUILD_DIR) clean
	$(MAKE) -C $(PKG_BUILD_DIR) \
		$(TARGET_CONFIGURE_OPTS) \
		CFLAGS="$(TARGET_CFLAGS)" \
		LDFLAGS="$(TARGET_LDFLAGS)" \
		release
endef

define Package/$(PKG_NAME)/install
	$(INSTALL_DIR) $(1)/usr/bin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/quectel-CM $(1)/usr/bin/quectel-CM-M

	$(INSTALL_DIR) $(1)/lib/netifd/proto
	$(INSTALL_BIN) ./files/rmnet.sh $(1)/lib/netifd/proto/rmnet.sh
	$(INSTALL_BIN) ./files/rmnet6.sh $(1)/lib/netifd/proto/rmnet6.sh

	$(INSTALL_DIR) $(1)/lib/netifd
	$(INSTALL_BIN) ./files/rmnet.script $(1)/lib/netifd/rmnet.script
	$(INSTALL_BIN) ./files/rmnet6.script $(1)/lib/netifd/rmnet6.script

	$(INSTALL_DIR) $(1)/etc/init.d
	$(INSTALL_BIN) ./files/rmnet_init.sh $(1)/etc/init.d/rmnet_init
endef

$(eval $(call BuildPackage,$(PKG_NAME)))
