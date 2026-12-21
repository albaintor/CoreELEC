# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="libadla-aml"
PKG_VERSION="87fb5800051e73f274b60db272c43aad21d465c0"
PKG_SHA256="1ef9b01f184d738c5fb00b1c8e5c5df74bf516725e253e78f4923cd78c3403d6"
PKG_ARCH="aarch64"
PKG_LICENSE="LicenseRef-nonfree"
PKG_SITE="https://github.com/numbqq/libadla_deb_aml"
PKG_URL="https://raw.githubusercontent.com/numbqq/libadla_deb_aml/${PKG_VERSION}/jammy/arm64/VIM4/libadla_0.6-202409_arm64.deb"
PKG_DEPENDS_TARGET="toolchain"
PKG_TOOLCHAIN="manual"
PKG_LONGDESC="Amlogic ADLA 1.4 VIM4 runtime and AM9 Pro inference test"

unpack() {
  mkdir -p "${PKG_BUILD}"
  ar p "${SOURCES}/${PKG_NAME}/${PKG_SOURCE_NAME}" data.tar.xz | tar -xJ -C "${PKG_BUILD}"
}

make_target() {
  ${CC} ${CFLAGS} -I"${PKG_BUILD}/usr/include" "${PKG_BUILD}/classify.c" \
    ${LDFLAGS} -L"${PKG_BUILD}/usr/lib/aarch64-linux-gnu" -lnnsdk -o "${PKG_BUILD}/am9-classify"
}

makeinstall_target() {
  for lib in libadla.so libnnsdk.so; do
    install -Dm0755 "${PKG_BUILD}/usr/lib/aarch64-linux-gnu/${lib}" "${INSTALL}/usr/lib/${lib}"
  done
  install -Dm0755 "${PKG_BUILD}/am9-classify" "${INSTALL}/usr/lib/am9/am9-classify"
  install -Dm0755 "${PKG_BUILD}/am9-npu-test" "${INSTALL}/usr/bin/am9-npu-test"
}
