# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="am9-video-processing"
PKG_VERSION="a9bc58e82f7ce825790067e7a0b19dd519869966"
PKG_SHA256="d9031c7eda3576e076924a82d4773a313ce024fbe8ae500219f4ffa3da69943d"
PKG_ARCH="aarch64"
PKG_LICENSE="GPL-2.0-or-later AND GPL-2.0-only"
PKG_SITE="https://github.com/albaintor/kodi-video-processing-am9"
PKG_URL="${PKG_SITE}/archive/${PKG_VERSION}.tar.gz"
PKG_DEPENDS_TARGET="toolchain libfmt opengl-meson"
PKG_TOOLCHAIN="cmake"
PKG_BUILD_FLAGS="+speed"
PKG_LONGDESC="Independent AM9 video processor ZIP for the experimental Kodi API"

pre_configure_target() {
  # Local test ZIP only; this recipe is deliberately not in the image.
  local assets="${PKG_BUILD}/.test-assets"
  python3 "${PKG_BUILD}/tools/prepare-test-assets.py" "${assets}"
  PKG_CMAKE_OPTS_TARGET+=" -DVP_ADDON_PLATFORM=linux-aarch64 \
    -DVP_GPU_MODEL=${assets}/flownet.bin -DVP_GPU_MODEL_LICENSE=${assets}/LICENSE.model \
    -DVP_ADLA_ROOT=${assets}/adla -DVP_MVC_ROOT=${assets}/edge264"
}

make_target() {
  cmake --build . --target video-processing-am9-zip
}

# The ZIP is built independently and installed by Kodi, never in the OS image.
makeinstall_target() {
  :
}
