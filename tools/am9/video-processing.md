# Independent AM9 MEMC extension test build (ABI 3)

The test image contains the Kodi ABI 3 host, Amlogic GE2D/DMA-BUF capture and
ADLA kernel driver, but no MEMC engine, ADLA inference runtime or RIFE models.
The previous ABI 2 image and extension remain separate for A/B comparisons.

```sh
export PROJECT=Amlogic-ce DEVICE=Amlogic-no ARCH=aarch64
make image
./scripts/build_mt am9-video-processing
find build.* -name 'video.processing.am9-0.2.1-linux-aarch64.zip'
```

The test-only extension recipe fetches its own hash-verified GPU, ADLA and
edge264 inputs. The ZIP is not installed into the image. Install it through
Kodi's Add-ons > Install from zip file, open the AM9 add-on Configure dialog
and select 2D/3D quality and cadence. If multiple processors are enabled,
select the AM9 processor in Settings > Player > Videos. Reopen playback.

The system-runtime override `/storage/.config/am9-system-adla` must be absent
for the bundled SDK on this clean image. The NPU kernel driver remains the
same. Do not redistribute a test ZIP containing the vendor runtime before
rights are clarified. The SDK and model files are local test inputs, not
maintained in this branch.

This recipe is only for integration tests; production support should require
only the ADLA driver and generic GE2D capture changes from CoreELEC, not any
AM9 extension-specific package.

## Follow a new CoreELEC version

`tools/am9/update.sh` rebases this branch on CoreELEC and its Kodi branch on the
Kodi version that CoreELEC selects, then pins Kodi and the last add-on commit.
Without option it stays local, `--push` publishes both branches. After a change
in Kodi or in the add-on alone, `--pin` updates the pins.

The previous branches remain available as `backup/<branch>`.
