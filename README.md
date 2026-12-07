<h1 align="center">DroidDac</h1>
<p align="center">
  <b>Fixes low hardware volume on the Apple USB-C to 3.5 mm DAC on Android</b>
</p>

<p align="center">
  <a href="https://github.com/shadowskytech/DroidDac/releases/latest">
    <img src="https://img.shields.io/github/v/release/shadowskytech/DroidDac?style=flat-square&color=88C0D0" alt="latest release">
  </a>
  <a href="LICENSE">
    <img src="https://img.shields.io/github/license/shadowskytech/DroidDac?style=flat-square&color=81A1C1" alt="license">
  </a>
  <a href="https://github.com/shadowskytech/DroidDac/releases">
    <img src="https://img.shields.io/github/downloads/shadowskytech/DroidDac/total?style=flat-square&color=8FBCBB" alt="downloads">
  </a>
</p>

DroidDac detects an attached Apple USB-C DAC (`0x05AC:0x110A`), requests USB permission if needed, and sets the DAC hardware gain to 100% (`0x7FFF`).

> [!IMPORTANT]
> Once **Auto apply** is enabled and Android is set to always open DroidDac on plug-in, the volume fix runs in the background without opening the main window.

## Download

Get the latest signed APK from [GitHub Releases](https://github.com/shadowskytech/DroidDac/releases/latest).

## Setup

1. Open **DroidDac** and grant the required audio permission.
2. Enable **Auto apply** if you want the gain fix applied automatically on DAC attach.
3. Plug in your DAC and accept Android's USB prompt (choose **Always** to avoid repeated prompts).
4. For manual **Apply Volume Fix**, pause audio playback ~3 seconds before applying to avoid cutting out USB audio output until replug.

## Building from source

```bash
git clone --recurse-submodules https://github.com/shadowskytech/DroidDac.git
cd DroidDac
./gradlew :app:assembleDebug
```

Requirements:
- Android 10 (API 29) or higher
- NDK `28.2.13676358` and CMake `3.22.1` (when building locally)

## Fork & Modifications (December 2026)

DroidDac is a modified fork of [100nandoo/KnobDroid](https://github.com/100nandoo/KnobDroid), originally built on [ibaiGorordo/libusbAndroidTest](https://github.com/ibaiGorordo/libusbAndroidTest) and [polhdez/usbDacVolumeAndroid](https://github.com/polhdez/usbDacVolumeAndroid).

Notable changes in this fork:
- Rebranded to **DroidDac** with Nord palette theme and launcher icon set
- Added direct UAC2 device-recipient write (`0x20`/`0xA0`) before interface-detach fallback (`0x21`)
- Fixed `libusb` session cleanup and uninitialized product-string buffer
- Added `UsbManager` permission request handling, decoupled `Auto apply` toggle, and active-playback manual apply warning

## License

Licensed under the GNU General Public License v3.0 — see [LICENSE](LICENSE).

Upstream Copyright (c) 2026 100nandoo  
DroidDac modifications (c) 2026 shadowskytech
