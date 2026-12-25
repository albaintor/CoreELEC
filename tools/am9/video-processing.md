# Independent AM9 MEMC extension test build

This branch builds Kodi with the experimental ABI 2 and its capture/cadence
adapter, but does not integrate the MEMC engine in Kodi. The prior
`am9-memc-integration-test` remains the direct reference. Build and install
the CoreELEC image and the extension ZIP separately:

```sh
export PROJECT=Amlogic-ce DEVICE=Amlogic-no ARCH=aarch64
make image
./scripts/build_mt am9-video-processing
find build.* -name 'video.processing.am9-0.1.0-linux-aarch64.zip'
```

On the AM9, copy the ZIP to an accessible location, enable installation from
unknown sources if needed, and choose Add-ons > Install from zip file.
Select the AM9 video processor under Settings > Player > Videos if multiple
processors are enabled. Reopen playback after choosing the existing quality
and cadence settings. Both OFF retains standard playback. Stop playback
before updating an in-use add-on.

The extension ZIP is built from its own public source repository and includes
the MIT RIFE GPU model and (for this local test recipe) the same pinned
Amlogic runtime libraries, wrapper and RIFE NPU model files as the existing
`libadla-aml` package. These artifacts are not committed into the extension
repository. Amlogic driver support and the system runtime are preserved in
the AM9 test image. For A/B comparisons of the bundled runtime versus the old
system runtime, create/remove `/storage/.config/am9-system-adla` and reopen
playback. The logs show the selected runtime, processing backend, cadence
and whether both eyes are distinct. Do not redistribute a test ZIP containing
the vendor runtime unless redistribution rights have been clarified.

The add-on can be rebuilt separately without 'make image' as long as its
ABI remains compatible. The hook remains a host prototype for 8-bit SDR
AM9 streams; HDR/UHD processing and other platforms are not yet supported.
