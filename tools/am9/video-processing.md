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
find build.* -name '*-linux-aarch64.zip'
```

This makes two ZIP files, to install from Kodi with Add-ons > Install from zip
file:

- `video.processing.am9`: motion interpolation of 2D, side by side, top and
  bottom and MVC video, 8 bit up to 1080p for each view.
- `videoprocessor.test`: copy, blended interpolation, upscaling and tone
  mapping of any format, to see whether the pictures arrive.

Choose the quality in the settings of the add-on. The only add-on that is
enabled is used without a selection. With several, select one in Settings >
Player > Videos > Video processing. Both ZIP files must be installed again
after an update of the image that changes the interface. Do not redistribute the first ZIP: it
contains the vendor runtime of the neural engine.

## What reaches an add-on

| Video | Format | Converted by |
|---|---|---|
| 8 bit up to 1080p, H.264, HEVC, MPEG-2, VC-1 | three planes, 8 bit | GE2D |
| 10 bit, HDR10, HLG, larger than 1080p, VP9, AV1 | NV12 or P010 | VICP |
| MVC, when the display reports 3D support | three planes, 8 bit, the views side by side | GE2D |
| interlaced, MV-HEVC, Dolby Vision, protected | not given, shown as usual | |

A stream that an add-on refuses is shown by the video layer as usual. The same
goes for streams that the video layer converts, from SDR to HDR for example.

An add-on gets MVC as side by side 3D, which is also how it is sent to the
display. Without an add-on for it, MVC is shown with frame packing as usual.

8 bit SDR video up to 1080p goes on in software when the hardware refuses it,
stays silent for three seconds, stops, or when its pictures cannot be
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

The output of an add-on is drawn on the graphics layer: it has the size of the
interface of Kodi, 1080p unless the interface is set to 4K, and HDR is mapped
to SDR.

If red and blue are swapped with 10 bit or 4K video:
`echo 0 > /sys/module/aml_media/parameters/am9_cb_first`

## Follow a new CoreELEC version

`tools/am9/update.sh` rebases this branch on CoreELEC and its Kodi branch on the
Kodi version that CoreELEC selects, then pins Kodi and the last add-on commit.
Without option it stays local, `--push` publishes both branches. After a change
in Kodi or in the add-on alone, `--pin` updates the pins.

The previous branches remain available as `backup/<branch>`.
