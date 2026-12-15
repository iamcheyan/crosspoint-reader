# X3 automatic test firmware

Every successful CI run from a push to `main` publishes an immutable GitHub
prerelease. Manual CI runs on `main` can publish one too. The tag includes the
base version, run ID, attempt and source commit. Failed checks never publish.
These are development builds, not physical-device-certified stable releases.

## Download

Open https://github.com/iamcheyan/crosspoint-reader/releases and select an
**X3 test firmware** prerelease. Download `crosspoint-*-x3-x4.bin`, `SHA256SUMS`
and `LICENSE`. `BUILD.json` records the exact source and build environment.
The shared ESP32-C3 image uses the existing `gh_release_rc` environment. This
fork's acceptance target is Xteink X3; other devices are not certified here.

Verify the downloaded binary against its SHA-256 entry before installing.
This is an application image, not a full-flash backup or factory recovery image.
Do not write it at flash address zero or use it on a different device family.

## Existing CrossPoint installation

Back up your SD card and ensure that you have a working recovery path and
sufficient battery charge. Rename the downloaded application to `firmware.bin`
and place it in the SD card root. In Settings, select **SD Card Firmware Update**,
choose the copied `.bin` file in the picker, and confirm installation. Do not
select **Check for updates**, which checks the online update service instead.
The device must already have compatible CrossPoint firmware and partition layout.
Do not assume automatic online OTA discovers these prereleases: this workflow
publishes downloads only and does not change the firmware's update service.

This release bundle does not provide a first-install procedure for a stock X3.
Do not treat it as a complete first-install package. For an already bricked device
only, `docs/fix-bricked-xteink.md` discusses invasive last-resort recovery; it is
not the installation guide for a working reader. Never erase the device without
a verified backup.

## Verification limits

Chinese/Japanese font installation and Japanese ruby rendering were exercised
in an X3 emulator. Physical X3 Wi-Fi, SD media, panel readability, complete glyph
coverage and OTA installation/reboot remain unverified. Back up before testing;
stop on resets, missing text, lost font selection or repeated download prompts.
Full reading fonts live on SD, separate from the built-in UI subsets.

## Maintainers

CI builds and uploads an artifact named `x3-release-<full commit SHA>` regardless
of an existing version tag. Publication follows the aggregate CI gate, uses only
that run's artifact, and creates a new prerelease instead of replacing old files.
The publish job alone receives `contents: write`; PRs cannot publish. Source and
SDK revisions and dependency license notices accompany the binary. The legacy
manual release workflows remain separate.
