# Video processor add-ons on the AM9

This image runs the video processor interface proposed to Kodi in
[xbmc/xbmc#31680](https://github.com/xbmc/xbmc/pull/31680). What the AM9 needs
on top of CoreELEC is small and does not depend on an add-on:

- Kodi: the commits of that pull request, and four that give it the pictures of
  the Amlogic decoder, MVC included, go on in software when the hardware does
  not deliver, and set the display up for interpolated and packed 3D video.
- Kernel: an ioctl of `amlvideo` that converts a decoded picture to a DMA-BUF,
  with VICP or GE2D, and the ADLA driver for the neural engine.

Everything else is in the add-ons, which are built and installed separately.
The branch `am9-video-processing-test-lean` has the previous interface (ABI 3)
with the same features. Both can be kept and updated side by side.

```sh
export PROJECT=Amlogic-ce DEVICE=Amlogic-no ARCH=aarch64
make image
./scripts/build_mt am9-video-processing
./scripts/build_mt kodi-video-processing-dtm
find build.* -name '*-linux-aarch64.zip'
```

This makes three ZIP files, to install from Kodi with Add-ons > Install from zip
file:

- `video.processing.am9`: motion interpolation of 2D, side by side, top and
  bottom and MVC video, 8-bit SDR from 23 through 30 fps inclusive, up to 1080p per view.
  PQ and HLG are excluded even when converted to 8 bits.
- `videoprocessor.test`: copy, blended interpolation, upscaling and tone
  mapping of any format, to see whether the pictures arrive.
- `videoprocessor.dtm`: dynamic tone mapping of HDR10 and HLG video, from
  [its own repository](https://github.com/albaintor/kodi-video-processing-dtm). The
  output is SDR on the AM9. Set the luminance of the projector or the display in its
  settings: lower is brighter.

Choose the quality in the settings of the add-on. Every add-on that is enabled is
asked for each video, and all that accept it process it one after another: the
second one gets the pictures that the first one has rendered. One of them can
change the rate. Settings > Player > Videos > First video processing add-on says
which one comes first, and a change applies to the next video. Two rules:

- `video.processing.am9` has to be the first one, as it renders from the decoded
  pictures. After another add-on it refuses the video and says so in the log.
- Each add-on costs GPU time. Disable `videoprocessor.test` when it is not needed,
  as it accepts any video in most modes.

The ZIP files must be installed again after an update of the image that changes
the interface. Kodi refuses the ones for another version, so it does not start
them by mistake. The current version is 1.1.0. Do not redistribute the first ZIP: it
contains the vendor runtime of the neural engine.

If Kodi reports the add-on is incompatible, compare the actual installed API
and build provenance (the latter is present in newly built images):

```sh
cat /usr/share/kodi/coreelec-kodi-build
cat /usr/share/kodi/addons/kodi.binary.instance.videoprocessor/addon.xml
cat /storage/.kodi/addons/video.processing.am9/addon.xml
```

When the versions differ, rebuild both packages from the same checkout:

```sh
git pull --ff-only
export PROJECT=Amlogic-ce DEVICE=Amlogic-no ARCH=aarch64
./scripts/clean kodi
./scripts/clean am9-video-processing
make image
./scripts/build_mt am9-video-processing
```

The same goes for `kodi-video-processing-dtm`. Do not edit an installed add-on's declared API version: its binary interface
may be different. The Kodi package now checks that the installed system add-on
manifest matches the source headers and includes the Kodi commit in the image.
The AM9 package checks that the installed SDK headers match this pinned source.

## What reaches an add-on

| Video | Format | Converted by |
|---|---|---|
| 8 bit up to 1080p, H.264, HEVC, MPEG-2, VC-1 | three planes, 8 bit | GE2D |
| 10 bit, HDR10, HLG, larger than 1080p, VP9, AV1 | NV12 or P010 | VICP |
| MVC, when the display reports 3D support | three planes, 8 bit, the views side by side | GE2D |
| interlaced, MV-HEVC, Dolby Vision, protected | not given, shown as usual | |

A stream that all add-ons refuse is shown by the video layer as usual. The same
goes for streams that the video layer converts, from SDR to HDR for example.

An add-on gets MVC as side by side 3D, which is also how it is sent to the
display. Without an add-on for it, MVC is shown with frame packing as usual.

8 bit SDR video up to 1080p goes on in software when the hardware refuses it,
stays silent for three seconds with enough input at normal speed (including
after a seek or a previous picture), fails, or when its pictures cannot be
converted: MVC with both views by the decoder of the add-on, other video by
FFmpeg. The log says why (`going on in software`).

The hardware is barely fast enough for MVC. The add-on leaves out pictures that
neither view refers to when the decoder falls behind, and interpolates over the
gap. Every ten seconds the log shows it:
`3D: skipped 12 of 120 disposable, ahead 180 ms, decoding 43.1 ms`. A film has
41.7 ms for each picture.

Twice the rate of a film needs a 48 Hz mode of the display, refresh rate
adjustment, and the mode in the whitelist if there is one. The largest mode is
preferred. Otherwise the add-on uses 60 Hz and says so.

For hardware MVC with interpolation, Kodi keeps source pairs in a six-slot queue
and samples them at the display refresh, instead of queuing synthetic frames.
On 3840-wide HDMI timings in SBS, Kodi draws on a surface of 3840x1080 when the
GUI has 1920x1080, so each eye keeps its 1920 columns. The GPU and the display
move this surface at each refresh, in the memory that the decoder uses too. Two
things keep the decoder fast enough, measured on the S6:

| surface | priority of the decoder | decoding of a pair |
|---|---|---|
| linear | 0 | 49 to 50 ms, half of the disposable pictures skipped |
| linear | f | 43 to 46 ms |
| compressed (AFBC, lossless) | f | 38.5 ms, nothing skipped |

Kodi uses AFBC when the GPU driver and the display accept it (`AML surface` in
the log). The add-on sets the priority during 3D (`the decoder goes first`).
`/storage/.config/am9-half-sbs` goes back to the surface of the GUI and
`/storage/.config/am9-linear-surface` to one without compression.
Stop and restart playback after changing these markers.

AM9 normally reuses Kodi's already imported planar textures for full-width MVC.
To isolate artifacts, `/storage/.config/am9-original-frames` bypasses synthesis
but leaves the Kodi processor, converted decoder buffers and display path active.
`/storage/.config/am9-no-host-textures` restores the separate module EGL import;
`/storage/.config/am9-dmabuf-no-egl` instead tests the module's CPU-upload path.
Stop/restart the film after each change and remove the marker after its test.

Processed video is on the surface of the GUI, which has 1920x1080 pixels in the 4K
modes. For all the pixels of 4K video, enable Settings > System > Display > Disable GUI
scaling. This needs four times as much of the GPU: compare `outputs/s` or `pictures/s`
in the log with the rate of the film.

The graphics layer only shows SDR. Add-ons are told so (`hdr` of the display is
false), with the luminances that the display reports for HDR. Those with PQ output
get it mapped to SDR by Kodi. The test add-on maps HDR to SDR itself.

## Checks on the box

Use a progressive 23.976 fps SDR clip, then a full MVC clip, then a 10-bit
HDR clip and a 50 fps clip. Enable MEMC 2D and 3D first. Test playback,
pause/resume and several seeks. The last two clips should bypass AM9 MEMC.
For a one-minute sample of each clip, compare these lines in kodi.log:

- `processes` or `does not process` after the name of each add-on, with its input and
  output, shows the chain.
- `AM9 MEMC` gives source and target. `AM9 input` counts direct mappings,
  copies and import failures. Check `ADLA completed` and `fallbackFast` too.
- `Video processor` counts distinct renderer uploads and original pictures.
  `Video processor display clock` reports held endpoints, obsolete source pairs
  and the queue depth. `Video processor cadence` and
  `Video processor display-clocked MVC` confirm activation.
  `AM9 MVC using Kodi's planar GLES textures` confirms single-import rendering.
- `AML DRM mode` gives the mode and surface: for Full SBS, check a 3840-wide
  surface in a 3840-wide HDMI mode with the projector set to SBS for 3D.
- `3D: skipped` tells every 240 pairs how long the decoder takes for one. It keeps
  up below about 50 ms.
- With debug logging, `AML DRM scanout` measures vblank frequency if the
  driver provides sequence timestamps. Zero means unavailable. Accepted
  flips also include GUI redraws and do not prove unique frames on the panel.
- `scene:` and `measure` of the tone mapping give the brightness that it found, and
  the time that it takes for a picture. A film has 41.7 ms for each.
- `going on in software` should only appear for an actual decoder failure.
- `importing planes as packed` is normal with the first 10 bit or 4K video, after
  an error or two of `CEGLImage`: the Mali driver only takes these pictures as
  plain bytes, which Kodi unpacks on the GPU.


If red and blue are swapped with 10 bit or 4K video:
`echo 0 > /sys/module/aml_media/parameters/am9_cb_first`

## Follow a new CoreELEC version

`tools/am9/update.sh` rebases this branch on CoreELEC and its Kodi branch on the
Kodi version that CoreELEC selects, then pins Kodi and the last commit of the add-ons.
Without option it stays local, `--push` publishes both branches. After a change
in Kodi or in the add-on alone, `--pin` updates the pins.

The previous branches remain available as `backup/<branch>`.
