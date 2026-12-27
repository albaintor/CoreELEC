# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="am9-video-processing"
PKG_VERSION="ce53d658f25b86e415916ae967a8ad84b6d2bbc2"
PKG_SHA256="ebd8879cf5cecf72dabde9b4c540f67a9dc947a079b5edeaf5e14b70a4df3fa2"
PKG_ARCH="aarch64"
PKG_LICENSE="GPL-2.0-or-later AND GPL-2.0-only"
PKG_SITE="https://github.com/albaintor/kodi-video-processing-am9"
PKG_URL="${PKG_SITE}/archive/${PKG_VERSION}.tar.gz"
PKG_DEPENDS_TARGET="toolchain kodi:host libfmt opengl-meson"
PKG_TOOLCHAIN="cmake"
PKG_BUILD_FLAGS="+speed"
PKG_LONGDESC="Video processor add-ons for the interface proposed to Kodi, as ZIP files"

pre_configure_target() {
  # The host SDK and the target Kodi are built from the same pinned source.
  # Fail on a stale sysroot instead of generating an incompatible binary ZIP.
  local sdk_source="$(get_build_dir kodi)/xbmc/addons/kodi-dev-kit/include/kodi"
  local sdk_installed="${SYSROOT_PREFIX}/usr/include/kodi" header
  for header in versions.h c-api/addon-instance/video_processor.h addon-instance/VideoProcessor.h; do
    cmp -s "${sdk_source}/${header}" "${sdk_installed}/${header}" ||
      die "Kodi SDK mismatch for ${header}: clean kodi and am9-video-processing, rebuild the image, then the ZIP."
  done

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
