# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="kodi-video-processing-dtm"
PKG_VERSION="36191409e786c5644b23dd17c64fd8e71b2d436f"
PKG_SHA256="c892b996fe437492e78a13344aa6287bf1d2fafc143c9391b741cc2a606f9484"
PKG_ARCH="aarch64"
PKG_LICENSE="GPL-2.0-or-later AND LGPL-2.1-or-later"
PKG_SITE="https://github.com/albaintor/kodi-video-processing-dtm"
PKG_URL="${PKG_SITE}/archive/${PKG_VERSION}.tar.gz"
PKG_DEPENDS_TARGET="toolchain kodi:host opengl-meson"
PKG_TOOLCHAIN="cmake"
PKG_BUILD_FLAGS="+speed"
PKG_LONGDESC="Dynamic tone mapping for the video processor interface proposed to Kodi, as a ZIP file"

pre_configure_target() {
  # The headers of another Kodi than the one in the image would give a ZIP that it refuses
  local sdk_source="$(get_build_dir kodi)/xbmc/addons/kodi-dev-kit/include/kodi"
  local sdk_installed="${SYSROOT_PREFIX}/usr/include/kodi" header
  for header in versions.h c-api/addon-instance/video_processor.h addon-instance/VideoProcessor.h; do
    cmp -s "${sdk_source}/${header}" "${sdk_installed}/${header}" ||
      die "Kodi SDK mismatch for ${header}: clean kodi and ${PKG_NAME}, rebuild the image, then the ZIP."
  done

  PKG_CMAKE_OPTS_TARGET+=" -DDTM_PLATFORM=linux-aarch64 \
    -DDTM_KODI_DEVKIT=${SYSROOT_PREFIX}/usr/include"
}

make_target() {
  cmake --build . --target zip
}

# The ZIP is built independently and installed by Kodi, never in the OS image.
makeinstall_target() {
  :
}
