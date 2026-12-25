# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="am9-video-processing"
PKG_VERSION="6a5518187e78b9316261c400c43616474602b42a"
PKG_SHA256="9079543be80390b52893264ca9dca954c07b8b95bfd1fdceb49a493aba4f31e3"
PKG_ARCH="aarch64"
PKG_LICENSE="GPL-2.0-or-later AND GPL-2.0-only"
PKG_SITE="https://github.com/albaintor/kodi-video-processing-am9"
PKG_URL="${PKG_SITE}/archive/${PKG_VERSION}.tar.gz"
PKG_DEPENDS_TARGET="toolchain libfmt opengl-meson libadla-aml"
PKG_DEPENDS_UNPACK="am9rife"
PKG_TOOLCHAIN="cmake"
PKG_LONGDESC="Independent AM9 video processor ZIP for the experimental Kodi API"

pre_configure_target() {
  PKG_CMAKE_OPTS_TARGET+=" -DVP_ADDON_PLATFORM=linux-aarch64 \
    -DVP_GPU_MODEL=$(get_build_dir am9rife)/flownet.bin \
    -DVP_GPU_MODEL_LICENSE=$(get_build_dir am9rife)/LICENSE \
    -DVP_ADLA_ROOT=$(get_build_dir libadla-aml)"
}

make_target() {
  cmake --build . --target video-processing-am9-zip
}

# The ZIP is built independently and installed by Kodi, never in the OS image.
makeinstall_target() {
  :
}
