# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="am9-video-processing"
PKG_VERSION="31720f45701d677bc171a4e86cf7ede54a9cc44a"
PKG_SHA256="f76dbdadcfb3d820540c5d0c135f091df1444d5d5214114722efd13bfa80914c"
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
