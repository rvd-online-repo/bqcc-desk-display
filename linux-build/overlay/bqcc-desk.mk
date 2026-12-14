include $(TOPDIR)/rules.mk

# BQCC desk display: prebuilt files staged on the Mac by linux-build/stage-rootfs.sh
# (deskstrip, mcud, AIC8800 Wi-Fi driver + firmware, init scripts, CA bundle, Wi-Fi and strip config).
# Installed as package/bqcc/bqcc-desk/Makefile by build-in-container.sh.
PKG_NAME:=bqcc-desk
PKG_VERSION:=1.0
PKG_RELEASE:=1
PKG_FILE_DEPENDS:=/out/rootfs-extra

include $(BUILD_DIR)/package.mk

define Package/bqcc-desk
  SECTION:=utils
  CATEGORY:=Utilities
  TITLE:=BQCC desk strip (clock, calendar, weather) with MCU keep-alive and AIC8800 Wi-Fi
  DEPENDS:=+libcurl +libopenssl +libpthread +wpad-basic +wpa-cli
endef

define Build/Prepare
	$(INSTALL_DIR) $(PKG_BUILD_DIR)
endef

define Build/Configure
endef

define Build/Compile
endef

define Package/bqcc-desk/install
	$(CP) /out/rootfs-extra/. $(1)/
endef

$(eval $(call BuildPackage,bqcc-desk))
