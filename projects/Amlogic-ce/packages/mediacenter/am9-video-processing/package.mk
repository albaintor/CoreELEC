# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="am9-video-processing"
PKG_VERSION="dc7a3386a41e8fbb6dae73fa17d8c4abd682724e"
PKG_SHA256="876a1d111270a9a9f1e901a1037fb42c84a9d07b691aef6d4219afc2dcb64709"
PKG_ARCH="aarch64"
PKG_LICENSE="GPL-2.0-or-later AND GPL-2.0-only"
PKG_SITE="https://github.com/albaintor/kodi-video-processing-am9"
PKG_URL="${PKG_SITE}/archive/${PKG_VERSION}.tar.gz"
PKG_DEPENDS_TARGET="toolchain kodi:host libfmt opengl-meson"
PKG_TOOLCHAIN="cmake"
PKG_BUILD_FLAGS="+speed"
PKG_LONGDESC="Video processor add-ons for the interface proposed to Kodi, as ZIP files"

pre_configure_target() {
  # Local test ZIP only; this recipe is deliberately not in the image.
  local assets="${PKG_BUILD}/.test-assets"
  python3 "${PKG_BUILD}/tools/prepare-test-assets.py" "${assets}"
  # kodi:host installs the add-on headers of the Kodi in the image
  PKG_CMAKE_OPTS_TARGET+=" -DVP_ADDON_PLATFORM=linux-aarch64 \
    -DVP_KODI_DEVKIT=${SYSROOT_PREFIX}/usr/include \
    -DVP_GPU_MODEL=${assets}/flownet.bin -DVP_GPU_MODEL_LICENSE=${assets}/LICENSE.model \
    -DVP_ADLA_ROOT=${assets}/adla -DVP_MVC_ROOT=${assets}/edge264"
}

make_target() {
  cmake --build . --target video-processing-am9-zip videoprocessor-test-zip
}

# The ZIP is built independently and installed by Kodi, never in the OS image.
makeinstall_target() {
  :
}
