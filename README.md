<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/diskos-wordmark-light.svg">
  <img src="docs/assets/diskos-wordmark-dark.svg" alt="diskOS" width="320">
</picture>

### A custom round-screen interface for the FiiO Snowsky Disc

[![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-3D424B?style=flat-square)](docs/INSTALL.md#host-support)
[![Release](https://img.shields.io/badge/release-v1.9.4-blue?style=flat-square)](CHANGELOG.md)
[![Upstream](https://img.shields.io/badge/upstream-diskOS%201.3.1-green?style=flat-square)](https://github.com/b0hemia/diskos)
[![Firmware](https://img.shields.io/badge/stock%20firmware-V2.09%20%7C%20V2.28%20%7C%20V2.40%20%7C%20V2.57%20%7C%20V2.73-4E9A06?style=flat-square)](docs/INSTALL.md#requirements)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-8EAF93?style=flat-square)](LICENSE)

[Overview](#overview) • [What's New](#whats-new-in-this-fork) • [Screenshots](#core-interface-screenshots) • [Installation](#installation) • [Good to Know](#good-to-know) • [Recovery](#troubleshooting--recovery) • [Docs](#documentation)

<br>

<img src="docs/assets/themes-home.png" alt="Eight diskOS themes on the Disc Home screen" width="100%">

</div>

## Overview

**diskOS** replaces the FiiO Snowsky Disc's default interface with a custom, themeable UI built for its round screen while keeping FiiO's native audio engine for bit-perfect local playback. This fork ([IniGisah/diskos](https://github.com/IniGisah/diskos)) builds on upstream [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.3.1 with extra audio, Bluetooth, power, and UI features.

### At a Glance

| Area | Highlights |
|---|---|
| **Interface & Themes** | 8 built-in themes, 30/60 FPS selector, custom Home wallpapers, custom screensavers, custom app icons, circular keyboard, and 12 languages (including RTL and complex scripts). |
| **Audio & EQ** | Bit-perfect native playback (FLAC, DSD, WAV, MP3, AAC, Opus), ReplayGain, AutoEQ `.txt` import, and automatic per-jack (`3.5mm` / `4.4mm`) and per-Bluetooth-device EQ switching. |
| **Bluetooth & Wireless** | Bidirectional `LHDC-V5` (up to 192 kHz / 24-bit), `LDAC`, `aptX-HD`, `aptX`, `AAC`, and `SBC`; 1% battery reporting; **BT to USB DAC**; **Beam** to Cast/AirPlay; and **AirPlay Receiving** (V2.40+). |
| **USB & Audio Modes** | Full-screen modes for External USB DAC (V2.40+), PC USB Sound Card, Bluetooth Receiver, and USB Storage. |
| **Wi-Fi Web Remote** | Control playback, volume, and the queue — and upload music directly to your MicroSD card — from any browser on your local Wi-Fi. |
| **Battery Care & Dual-Boot** | Hardware charge limits (60%–95%), **Charge to 100% Once**, 24-hour usage dial, and instant **Volume Up** dual-boot back to stock FiiO UI. |

> [!IMPORTANT]
> - Your MicroSD music and personal data are **not wiped** during installation.
> - Hold **Volume Up** while powering on anytime to **dual-boot** into the stock FiiO UI.
> - USB recovery mode normally lets you re-flash stock firmware if a flash fails — though recovery is **not guaranteed** on every unit or failure mode.
> - diskOS **cannot** be installed from the Disc's built-in "System updates" menu; use the desktop installer over USB.

## What's New in This Fork

Preserves all upstream [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.3.1 features (V2.73 support, Beam to Cast/AirPlay, AirPlay Receiving, third-party apps, ReplayGain, complex script shaping, and custom screensavers) and adds:

### Bluetooth Audio & Receiver

- **High-Res Codec Suite**: Bidirectional `LHDC-V5` (up to 192 kHz / 24-bit), `LDAC`, `aptX-HD`, `aptX`, `AAC`, and `SBC` with live codec switching and low-latency mode.
- **Better Controls & Battery Info**: 1% battery reporting for headphones and phones, paired-source filtering, and earbud touch controls.

| BT TX (LHDC-V5 & Battery) | BT Receiver Mode |
|:---:|:---:|
| <img src="docs/tour/bt-tx-lhdc.png" width="220" alt="Bluetooth TX active with LHDC-V5 and 1% headphone battery"><br><sub>LHDC-V5 TX & 1% battery reporting</sub> | <img src="docs/tour/mode-lockdown-bt.png" width="220" alt="Bluetooth Receiver mode"><br><sub>Phone controls & codec badge</sub> |

| Device Selection | Codec Selector |
|:---:|:---:|
| <img src="docs/tour/bt-devices.png" width="220" alt="Bluetooth device selection"><br><sub>Select paired sources</sub> | <img src="docs/tour/bt-codec.png" width="220" alt="Bluetooth codec selector"><br><sub>Switch codecs live</sub> |

### External USB DAC & BT to USB DAC

- **BT to USB DAC**: Stream Bluetooth audio from your phone through the Disc to an external USB DAC, with automatic pause and reconnect recovery on unplug/replug.
- **Dedicated Mode Screens**: Clean full-screen hubs for External USB DAC (V2.40+) and PC USB Sound Card mode with live sample-rate badges.

| External USB DAC Mode | PC USB Sound Card Mode |
|:---:|:---:|
| <img src="docs/tour/mode-usb-audio.png" width="220" alt="External USB DAC mode"><br><sub>External USB DAC host audio</sub> | <img src="docs/tour/mode-lockdown-usb.png" width="220" alt="PC USB Sound Card mode"><br><sub>Bit-perfect PC sound card</sub> |

### Track Artwork, Browsing & Custom App Icons

- **Album Art Thumbnails**: 36×36 artwork tiles across song, folder, playlist, search, and Up Next lists, plus an Artwork Management hub to inspect caches or generate thumbnails.
- **Smooth Motion & Custom Icons**: 30/60 FPS selector, touch-following scrolling, and custom PNG icons for installed third-party apps.

| Track Artwork in Lists | Folder Browser |
|:---:|:---:|
| <img src="docs/tour/track-artwork.png" width="220" alt="Track artwork thumbnails in Songs list"><br><sub>Thumbnails & A–Z quick scroll</sub> | <img src="docs/tour/folder-browser.png" width="220" alt="Folder Browser"><br><sub>Folder playback & queue</sub> |

| Artwork Management | Custom App Icons |
|:---:|:---:|
| <img src="docs/tour/artwork-manager.png" width="220" alt="Artwork Management"><br><sub>Cache status & generator</sub> | <img src="docs/tour/apps.png" width="220" alt="Apps screen with custom PNG icons for third-party apps"><br><sub>Third-party PNG app icons</sub> |

### Battery Care, AutoEQ & UI Polish

- **Battery Care & Power**: 60%–95% hardware charge limits, **Charge to 100% Once**, charge current/temperature limits, live mA telemetry, 24-hour usage dial, optional Touch-to-Wake, and single-press wake.
- **AutoEQ & Smart Switching**: Import `.txt` AutoEQ profiles with parametric band previews, 3.5mm/4.4mm jack detection, and automatic per-jack / per-Bluetooth EQ switching.
- **Everyday Polish**: Custom Home wallpapers, live Wi-Fi/Bluetooth connection dots on Home and Quick Settings, and modal touch isolation to stop stray edge swipes behind dialogs.

| 24-Hour Battery Dial | Quick Settings Drawer |
|:---:|:---:|
| <img src="docs/tour/battery-dial.png" width="220" alt="24-Hour Battery Dial"><br><sub>24h history & live mA telemetry</sub> | <img src="docs/tour/quick-settings.png" width="220" alt="Quick Settings drawer"><br><sub>Live Wi-Fi/BT dots & Mode tile</sub> |

| Custom EQ Preview | Custom Home Wallpaper |
|:---:|:---:|
| <img src="docs/tour/equalizer.png" width="220" alt="Custom EQ parametric band preview and AutoEQ slot"><br><sub>Parametric bands & slot rename</sub> | <img src="docs/tour/home-custom-wallpaper.png" width="220" alt="Home screen with custom wallpaper"><br><sub>Custom PNG home background</sub> |

### Wi-Fi Web Remote & File Manager

- **Browser Control & Uploads**: Control playback, volume, and the queue — and drag-and-drop music onto your MicroSD card — from any phone or desktop browser on the same Wi-Fi.
- **No Reflash Needed**: Install and update the web server directly on your MicroSD card without reflashing the player.

<div align="center">
  <img src="docs/tour/webserver-device.png" width="220" alt="On-Device Web Server control screen"><br>
  <sub>On-device toggle & port address</sub>
</div>

<br>

| Player | Queue | File Manager | Settings |
|:---:|:---:|:---:|:---:|
| <img src="docs/tour/webui-player.png" width="160" alt="Web UI Player"><br><sub>Playback & volume</sub> | <img src="docs/tour/webui-queue.png" width="160" alt="Web UI Queue"><br><sub>Jump to any track</sub> | <img src="docs/tour/webui-files.png" width="160" alt="Web UI Files"><br><sub>Upload & browse music</sub> | <img src="docs/tour/webui-settings.png" width="160" alt="Web UI Settings"><br><sub>Audio & sleep timers</sub> |

See the **[Web UI & Remote Control Guide](docs/WEBUI.md)** to get started, or read the full breakdown in **[Release Notes (v1.9.4)](docs/RELEASE_NOTES_1.9.4.md)** and **[CHANGELOG.md](CHANGELOG.md)**.

## Core Interface Screenshots

| Home Screen | Now Playing | Album Cover Flow |
|:---:|:---:|:---:|
| <img src="docs/tour/home.png" width="220" alt="diskOS Home Screen"><br><sub>Live track info & clock</sub> | <img src="docs/tour/now-playing.png" width="220" alt="Now Playing screen"><br><sub>Playback controls & progress ring</sub> | <img src="docs/tour/cover-flow.png" width="220" alt="Album cover flow"><br><sub>Visual album carousel</sub> |

| Beam to Cast & AirPlay | AirPlay Receiving | Circular Keyboard |
|:---:|:---:|:---:|
| <img src="docs/tour/beam-picker.png" width="220" alt="Beam picker for Cast and AirPlay"><br><sub>Stream to network speakers</sub> | <img src="docs/tour/airplay-receiving.png" width="220" alt="AirPlay receiving screen"><br><sub>Wireless Hi-Fi speaker mode</sub> | <img src="docs/tour/keyboard.png" width="220" alt="Circular keyboard"><br><sub>Round-screen text entry</sub> |

Explore every screen, theme, and setting in the **[Complete Interface Tour](docs/TOUR.md)**.

## Installation

| Requirement | Details |
|---|---|
| **Device** | FiiO Snowsky Disc |
| **Stock Firmware** | V2.09, V2.28, V2.40, V2.57, or V2.73 *(AirPlay Receiving & External USB DAC require V2.40+; third-party app handover & DSD256/D2P require V2.73)* |
| **Computer** | Windows 10/11 (x64), macOS (Apple Silicon prebuilt; Intel from source), or Linux (x86-64) |
| **Cable & Time** | Direct USB-C data cable (avoid unpowered hubs) and ~20 uninterrupted minutes |

> [!NOTE]
> diskOS does **not** redistribute FiiO's firmware. The installer downloads or accepts your official FiiO firmware ZIP and builds the image locally on your computer.

### 1. Get the Installer

Download the release archive for your OS from [Releases](https://github.com/IniGisah/diskos/releases):

#### Windows

> Do **not** `git clone` the repository on Windows — use the prebuilt release ZIP instead.

1. Download and extract **`diskos-installer-windows-x86_64.zip`** to a normal folder under your user account.
2. Launch **`diskos-installer.exe`**. If Windows SmartScreen appears, click **More info > Run anyway**.
3. When your Disc is connected in flash mode, click **Set up USB driver...** if prompted.

#### macOS

1. Download **`diskos-installer-macos-arm64.tar.gz`** and double-click to extract it.
2. Drag **diskOS Installer.app** to `/Applications` (or another writable folder).
3. Open **diskOS Installer.app**. If Gatekeeper blocks it, go to **System Settings > Privacy & Security > Open Anyway** and confirm **Open**.

#### Linux

1. Download and extract **`diskos-installer-linux-x86_64.tar.gz`**.
2. Install Python 3, Tk, and libusb:
   ```bash
   # Debian / Ubuntu
   sudo apt install python3 python3-venv python3-tk libusb-1.0-0

   # Arch / CachyOS
   sudo pacman -S python tk libusb

   # Fedora
   sudo dnf install python3 python3-tkinter libusb1
   ```
3. Install the USB permission rule once (do **not** run the installer with `sudo`):
   ```bash
   sudo cp udev/70-diskos-maskrom.rules /etc/udev/rules.d/
   sudo udevadm control --reload-rules && sudo udevadm trigger
   ```
4. Run one-time setup and launch the installer:
   ```bash
   ./install.sh
   ./diskos-installer doctor
   ./diskos-installer
   ```

### 2. Flash Your Disc

1. **Check your current firmware version** (stock UI: **Settings > System Settings > About device**; diskOS: **Settings > Device > Device Info > Firmware**). Select that exact version in the installer and click **Get firmware**.
2. **Power the Disc completely off.**
3. **Hold Volume Down** and plug the USB-C cable directly into your computer. A black screen means it is in flash mode.
4. Review the Ready list, click **Install diskOS...**, tick the confirmation box, and click **Begin flash (~6 min)**.
5. Keep your computer awake and connected until verification finishes, then restart. diskOS finishes setup automatically on first boot.

> [!TIP]
> **Dual-Boot**: Hold **Volume Up** while powering on to boot into stock FiiO UI anytime, or change the default under **Settings > Device > Default UI**.

*Need source builds, CLI options, or detailed error codes? See the **[Complete Installation Guide](docs/INSTALL.md)**.*

## Good to Know

- **2.4 GHz Wi-Fi only** — the Disc's wireless chip does not support 5 GHz networks.
- **Flash-mode USB quirks** — USB flash mode occasionally stalls on connect. Unplug, power off, hold **Volume Down**, and reconnect to retry.
- **AutoEQ shelf filters** — peaking filters import directly; shelf filters prompt you to **Skip** or **Approximate** during import.

See the **[Hardware Capability Map](docs/HARDWARE.md)** for full specs and limitations.

## Troubleshooting & Recovery

If a flash stops early or fails to finish:

1. Unplug USB and hold **Power** for ~6–10 seconds to turn the Disc completely off.
2. Hold **Volume Down** and reconnect USB to re-enter flash mode. The recovery bootloader lives in read-only chip memory, so a failed flash is normally recoverable — though recovery is **not guaranteed** on every unit or failure mode.
3. Click **Restore stock firmware...** in the installer (or run `./diskos-installer restore-stock`), or retry the install.

See **[Error Codes & Troubleshooting](docs/INSTALL.md#error-codes)** and **[RECOVERY.txt](RECOVERY.txt)** for step-by-step recovery help.

## Documentation

### User Guides

| Guide | Description |
|---|---|
| [**Installation Guide**](docs/INSTALL.md) | Full setup, source builds, CLI options, and error codes. |
| [**Interface Tour**](docs/TOUR.md) | Tour of every screen, theme, gesture, and setting. |
| [**Web UI & Remote Control**](docs/WEBUI.md) | Using the browser remote and wireless file manager. |
| [**Privacy & Network Use**](docs/PRIVACY.md) | What connects to the network and what stays offline. |
| [**Release Notes (v1.9.4)**](docs/RELEASE_NOTES_1.9.4.md) | Highlights and upgrade notes for the latest release. |
| [**Changelog**](CHANGELOG.md) | Complete version-by-version history. |
| [**Emergency Recovery**](RECOVERY.txt) | Offline recovery checklist if a flash is interrupted. |

### Technical & Developer Docs

| Guide | Description |
|---|---|
| [**Documentation Index**](docs/README.md) | Full index of every guide in `docs/`. |
| [**Hardware Capability Map**](docs/HARDWARE.md) | SoC, DAC, battery, wireless, and storage details. |
| [**Design System**](docs/DESIGN_SYSTEM.md) | Round-screen layout rules, colors, and typography. |
| [**Developer Workflow**](docs/DEV_WORKFLOW.md) | Compiling the UI, emulator testing, and debugging. |
| [**IPC Command Map**](docs/COMMAND_MAP.md) | Communication protocol with FiiO's audio engine. |
| [**Reverse Engineering**](docs/RE_CATALOGUE.md) | Notes on stock binaries, libraries, and hardware controls. |

## Contributing, Credits & License

- **Support & Issues**: Report bugs or ask questions in [GitHub Issues](https://github.com/IniGisah/diskos/issues).
- **Contributing & Security**: Read [CONTRIBUTING.md](CONTRIBUTING.md) before changing flashing or security-sensitive code, and report vulnerabilities privately via [SECURITY.md](SECURITY.md).
- **Credits**: Built on upstream [b0hemia/diskos](https://github.com/b0hemia/diskos) (GPL-3.0-or-later). The NAND flasher writer, battery I2C register findings, AutoEQ import concepts, and fast-scan ideas are credited to [olegantonyan/discfw](https://github.com/olegantonyan/discfw) (GPL-3.0-or-later). LHDC-V5 Bluetooth audio uses [WillyBilly06/LHDC-V5-Encoder](https://github.com/WillyBilly06/LHDC-V5-Encoder) and [WillyBilly06/LHDC-V5-Decoder](https://github.com/WillyBilly06/LHDC-V5-Decoder) (Apache-2.0; see [NOTICE.md](NOTICE.md) for Savitech codec licensing notes).
- **License**: GNU GPL v3.0 or later; see [LICENSE](LICENSE). Third-party notices and corresponding source details live in [NOTICE.md](NOTICE.md), [SPL_SOURCE.md](SPL_SOURCE.md), and [licenses/](licenses/).

> [!WARNING]
> Do not redistribute generated `diskos_*.bin` images — they contain FiiO's root filesystem. Build them locally from official firmware and share the installer instead.
