<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/diskos-wordmark-light.svg">
  <img src="docs/assets/diskos-wordmark-dark.svg" alt="diskOS" width="320">
</picture>

### A custom round-screen interface for the FiiO Snowsky Disc

[![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-3D424B?style=flat-square)](docs/INSTALL.md#host-support)
[![Release](https://img.shields.io/badge/release-v1.9.3-blue?style=flat-square)](CHANGELOG.md)
[![Upstream](https://img.shields.io/badge/upstream-diskOS%201.3.1-green?style=flat-square)](https://github.com/b0hemia/diskos)
[![Firmware](https://img.shields.io/badge/stock%20firmware-V2.09%20%7C%20V2.28%20%7C%20V2.40%20%7C%20V2.57%20%7C%20V2.73-4E9A06?style=flat-square)](docs/INSTALL.md#requirements)
[![Docs](https://img.shields.io/badge/docs-complete-informational?style=flat-square)](docs/README.md)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-8EAF93?style=flat-square)](LICENSE)

[Differences from Upstream](#differences-from-upstream) • [Features](#features) • [Screenshots](#screenshots) • [Installation](#installation) • [Web Remote](#web-remote-control) • [Good to Know](#good-to-know) • [Recovery](#troubleshooting--recovery) • [Documentation](#documentation)

<br>

<img src="docs/assets/themes-home.png" alt="Eight diskOS themes on the Disc Home screen" width="100%">

</div>

## What is diskOS?

**diskOS** replaces the FiiO Snowsky Disc's default interface with a custom, themeable UI designed for its round screen, while keeping FiiO's native audio engine for bit-perfect local playback.

This fork ([IniGisah/diskos](https://github.com/IniGisah/diskos)) builds on upstream [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.3.1, keeping all upstream features while adding extra audio, Bluetooth, power, and UI enhancements.

> [!IMPORTANT]
> - Your music on the MicroSD card and personal data are **not wiped** when installing diskOS.
> - You can **dual-boot** into the stock FiiO UI anytime by holding **Volume Up** while powering on.
> - If a flash goes wrong, the Disc's built-in USB recovery mode normally lets you re-flash stock firmware — though recovery is **not guaranteed** on every unit or failure mode.
> - diskOS **cannot** be installed from the Disc's built-in "System updates" menu; you must use the desktop installer over USB.

## Differences from Upstream

This fork preserves all upstream [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.3.1 features (V2.73 support, Beam to Cast/AirPlay, AirPlay Receiving, third-party apps, ReplayGain, complex script shaping, custom screensavers, and more) and adds:

### Bluetooth Audio & Receiver
- **Full High-Res Codec Suite**: Bidirectional `LHDC-V5` (up to 192 kHz / 24-bit), `LDAC`, `aptX-HD`, `aptX`, `AAC`, and `SBC` with live codec switching and low-latency mode.
- **Smarter Controls & Battery Info**: 1% Bluetooth battery reporting for headphones and connected phones, paired-source filtering, and earbud touch playback controls.

| BT Receiver Mode | Device Selection | Codec Selector |
|:---:|:---:|:---:|
| <img src="docs/tour/mode-lockdown-bt.png" width="220" alt="Bluetooth Receiver mode"><br><sub>Phone controls & codec badge</sub> | <img src="docs/tour/bt-devices.png" width="220" alt="Bluetooth device selection"><br><sub>Select paired sources</sub> | <img src="docs/tour/bt-codec.png" width="220" alt="Bluetooth codec selector"><br><sub>Switch codecs live</sub> |

### External USB DAC & BT to USB DAC
- **BT to USB DAC**: Stream Bluetooth audio from your phone through the Disc to an external USB DAC, with automatic pause and reconnect recovery on unplug/replug.
- **Dedicated Mode Screens**: Clean full-screen hubs for External USB DAC (V2.40+) and PC USB Sound Card mode with sample-rate badges.

| External USB DAC Mode | PC USB Sound Card Mode |
|:---:|:---:|
| <img src="docs/tour/mode-usb-audio.png" width="220" alt="External USB DAC mode"><br><sub>External USB DAC host audio</sub> | <img src="docs/tour/mode-lockdown-usb.png" width="220" alt="PC USB Sound Card mode"><br><sub>Bit-perfect PC sound card</sub> |

### Track Artwork & Browsing
- **Album Art Thumbnails**: 36×36 artwork tiles across song, folder, playlist, search, and Up Next lists, plus an Artwork Management screen to check cache status or generate thumbnails on demand.
- **Smooth Motion & Custom App Icons**: 30/60 FPS selector with touch-following scrolling and custom PNG icons for installed apps.

| Track Artwork in Lists | Folder Browser | Artwork Management |
|:---:|:---:|:---:|
| <img src="docs/tour/track-artwork.png" width="220" alt="Track artwork thumbnails in Songs list"><br><sub>Thumbnails & A–Z quick scroll</sub> | <img src="docs/tour/folder-browser.png" width="220" alt="Folder Browser"><br><sub>Folder playback & queue</sub> | <img src="docs/tour/artwork-manager.png" width="220" alt="Artwork Management"><br><sub>Cache status & generator</sub> |

### Wi-Fi Web Remote & File Manager
- **Browser Control & Wireless Uploads**: Control playback, volume, and the queue — and drag-and-drop music files onto your MicroSD card — from any phone or computer browser over Wi-Fi.
- **No Reflash Needed**: Install and update the web server directly on your MicroSD card without reflashing the player.

| On-Device Web Server | Browser Remote Player |
|:---:|:---:|
| <img src="docs/tour/webserver-device.png" width="220" alt="On-Device Web Server control screen"><br><sub>Live toggle & port address</sub> | <img src="docs/tour/webui-player.png" width="220" alt="Web UI Player remote control"><br><sub>Remote control & queue</sub> |

### Battery Care, AutoEQ & UI Polish
- **Battery Care & Power**: Hardware charge limits (60%–95%) with **Charge to 100% Once**, charge current and temperature limits, live battery draw telemetry, a 24-hour circular usage dial, optional Touch-to-Wake, single-press power wake, and a smooth safe-shutdown animation.
- **AutoEQ & Smart Switching**: Import `.txt` AutoEQ profiles from your MicroSD card with parametric band previews, live 3.5mm/4.4mm jack detection, and automatic EQ preset switching per wired jack and per Bluetooth device.
- **Everyday Polish**: Live Wi-Fi and Bluetooth connection indicators on Home and Quick Settings, and modal touch isolation that prevents accidental edge swipes or scrolling while dialogs are open.

| 24-Hour Battery Dial | Quick Settings Drawer | Modal Touch Isolation |
|:---:|:---:|:---:|
| <img src="docs/tour/battery-dial.png" width="220" alt="24-Hour Battery Dial"><br><sub>Charge history & runtime dial</sub> | <img src="docs/tour/quick-settings.png" width="220" alt="Quick Settings drawer"><br><sub>Live status & quick toggles</sub> | <img src="docs/tour/mode-lockdown-modal.png" width="220" alt="Modal touch isolation and scrim"><br><sub>Clean modal focus & scrim</sub> |

*For the full release-by-release breakdown and technical details, see [Release Notes (v1.9.3)](docs/RELEASE_NOTES_1.9.3.md) and [CHANGELOG.md](CHANGELOG.md).*

## Features

- **Round-Screen Interface & Themes** — 8 built-in themes (Bauhaus, Blueprint, Hi-Fi, Terminal, Stone, Zine, and more), a 30/60 FPS selector, album art thumbnails across song, folder, playlist, and search lists, custom screensavers, custom app icons, a circular keyboard, and 11 languages including right-to-left and complex scripts.
- **Bit-Perfect Audio & Smart EQ** — Keeps FiiO's native audio playback (FLAC, DSD, WAV, MP3, AAC, and Opus), with ReplayGain, AutoEQ `.txt` profile import, and automatic per-device / per-jack EQ switching that remembers separate profiles for 3.5mm, 4.4mm, and each Bluetooth device.
- **Bluetooth & Wireless Streaming** — High-resolution Bluetooth TX & RX (`LHDC-V5`, `LDAC`, `aptX-HD`, `aptX`, `AAC`, and `SBC`), live codec switching, low-latency mode, 1% Bluetooth battery reporting, **BT to USB DAC** mode (stream from your phone through the Disc to an external USB DAC with automatic replug recovery), **Beam** to Cast/AirPlay speakers, and **AirPlay Receiving** (V2.40+).
- **Dedicated Audio Modes** — Clean full-screen views for External USB DAC (V2.40+), PC USB Sound Card, Bluetooth Receiver, and USB Storage, plus live Wi-Fi and Bluetooth connection indicators on Home and Quick Settings.
- **Wi-Fi Web Remote** — Control playback, volume, and the queue — and drag-and-drop music files onto your MicroSD card — from any phone or desktop browser on the same Wi-Fi network.
- **Battery Care & Power Controls** — Hardware charge limits (60%–95%) and **Charge to 100% Once**, a 24-hour circular battery usage dial, optional Touch-to-Wake, single-press power button wake, and a safe low-battery shutdown countdown.
- **Instant Dual-Boot** — Hold **Volume Up** at startup to boot into the stock FiiO interface anytime, or change the default UI in **Settings > Device > Default UI**.

## Screenshots

| Home Screen | Now Playing | Album Cover Flow |
|:---:|:---:|:---:|
| <img src="docs/tour/home.png" width="220" alt="diskOS Home Screen"><br><sub>Live track info & clock</sub> | <img src="docs/tour/now-playing.png" width="220" alt="Now Playing screen"><br><sub>Playback controls & progress ring</sub> | <img src="docs/tour/cover-flow.png" width="220" alt="Album cover flow"><br><sub>Visual album carousel</sub> |

| Beam to Cast & AirPlay | AirPlay Receiving | Circular Keyboard |
|:---:|:---:|:---:|
| <img src="docs/tour/beam-picker.png" width="220" alt="Beam picker for Cast and AirPlay"><br><sub>Stream to network speakers</sub> | <img src="docs/tour/airplay-receiving.png" width="220" alt="AirPlay receiving screen"><br><sub>Wireless Hi-Fi speaker mode</sub> | <img src="docs/tour/keyboard.png" width="220" alt="Circular keyboard"><br><sub>Round-screen text entry</sub> |

Explore every screen, theme, and setting in the **[Complete Interface Tour](docs/TOUR.md)**.

### Web Remote Control

Manage playback and copy music wirelessly from any browser on your local Wi-Fi network:

| Player | Queue | File Manager | Settings |
|:---:|:---:|:---:|:---:|
| <img src="docs/tour/webui-player.png" width="160" alt="Web UI Player"><br><sub>Playback & volume</sub> | <img src="docs/tour/webui-queue.png" width="160" alt="Web UI Queue"><br><sub>Jump to any track</sub> | <img src="docs/tour/webui-files.png" width="160" alt="Web UI Files"><br><sub>Upload & browse music</sub> | <img src="docs/tour/webui-settings.png" width="160" alt="Web UI Settings"><br><sub>Audio & sleep timers</sub> |

See the **[Web UI & Remote Control Guide](docs/WEBUI.md)** to get started.

## Requirements

| Requirement | Details |
|---|---|
| **Device** | FiiO Snowsky Disc |
| **Stock Firmware** | V2.09, V2.28, V2.40, V2.57, or V2.73 *(AirPlay Receiving & USB Audio Out require V2.40+; third-party app handover & DSD256/D2P require V2.73)* |
| **Computer** | Windows 10/11 (x64), macOS (Apple Silicon prebuilt; Intel from source), or Linux (x86-64) |
| **Cable & Time** | Direct USB-C data cable (avoid unpowered hubs) and ~20 uninterrupted minutes |

> [!NOTE]
> diskOS does **not** redistribute FiiO's firmware. The installer downloads or accepts your official FiiO firmware ZIP and builds the image locally on your computer.

## Installation

Download the installer for your operating system from the [Releases](https://github.com/IniGisah/diskos/releases) page, then follow the flashing steps below.

### Windows

> Do **not** `git clone` the repository on Windows — use the prebuilt Windows release ZIP instead.

1. Download and extract **`diskos-installer-windows-x86_64.zip`** from [Releases](https://github.com/IniGisah/diskos/releases) to a normal folder under your user account.
2. Launch **`diskos-installer.exe`**. If Windows SmartScreen appears, click **More info > Run anyway**.
3. When your Disc is connected in flash mode, click **Set up USB driver...** if prompted.
4. Continue to [Flashing Your Disc](#flashing-your-disc) below.

### macOS

1. Download **`diskos-installer-macos-arm64.tar.gz`** from [Releases](https://github.com/IniGisah/diskos/releases) and double-click to extract it.
2. Drag **diskOS Installer.app** to `/Applications` (or another writable folder).
3. Open **diskOS Installer.app**. If Gatekeeper blocks it, go to **System Settings > Privacy & Security > Open Anyway** and confirm **Open**.
4. Continue to [Flashing Your Disc](#flashing-your-disc) below.

### Linux

1. Download and extract **`diskos-installer-linux-x86_64.tar.gz`** from [Releases](https://github.com/IniGisah/diskos/releases).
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
5. Continue to [Flashing Your Disc](#flashing-your-disc) below.

### Flashing Your Disc

1. **Check your Disc's current firmware version** (in stock UI: **Settings > System Settings > About device**; in diskOS: **Settings > Device > Device Info > Firmware**). Select that exact version in the installer and click **Get firmware**.
2. **Power the Disc completely off.**
3. **Hold Volume Down** and plug the USB-C cable directly into your computer. The screen stays black — that means it is in flash mode.
4. Check the Ready list in the installer, click **Install diskOS...**, tick the confirmation box, and click **Begin flash (~6 min)**.
5. Keep your computer awake and the cable plugged in until verification finishes, then restart the Disc. diskOS finishes setting up automatically on first boot.

> [!TIP]
> **Dual-Boot**: Hold **Volume Up** while powering on to boot into the stock FiiO interface anytime, or change your default UI under **Settings > Device > Default UI**.

*Need to build from source, use the command line, or read detailed error codes? See the **[Complete Installation Guide](docs/INSTALL.md)**.*

## Good to Know

- **2.4 GHz Wi-Fi only** — the Disc's hardware does not support 5 GHz networks.
- **Firmware-dependent features** — AirPlay Receiving and External USB DAC output require stock firmware V2.40 or newer; third-party app handover and DSD256/D2P require V2.73.
- **Flash-mode USB quirks** — the player's USB flash mode occasionally stalls on connect. If it does, unplug the cable, power off the Disc, hold **Volume Down**, and reconnect to retry.
- **AutoEQ shelf filters** — peaking filters import directly; shelf filters prompt you to **Skip** or **Approximate** during import.

For full hardware specifications and limitations, see the **[Hardware Capability Map](docs/HARDWARE.md)**.

## Troubleshooting & Recovery

If a flash stops early or fails to finish:

1. Unplug the USB cable and hold **Power** for ~6–10 seconds to turn the Disc completely off.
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
| [**Release Notes (v1.9.3)**](docs/RELEASE_NOTES_1.9.3.md) | Highlights and upgrade notes for the latest release. |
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

- **Contributing & Security**: Bug reports, docs fixes, and focused patches are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) before changing flashing or security-sensitive code, and report vulnerabilities privately through [SECURITY.md](SECURITY.md).
- **Credits**: Built on upstream [b0hemia/diskos](https://github.com/b0hemia/diskos) (GPL-3.0-or-later). The NAND flasher writer, battery I2C register findings, AutoEQ import concepts, and fast-scan ideas are credited to [olegantonyan/discfw](https://github.com/olegantonyan/discfw) (GPL-3.0-or-later). LHDC-V5 Bluetooth audio uses [WillyBilly06/LHDC-V5-Encoder](https://github.com/WillyBilly06/LHDC-V5-Encoder) and [WillyBilly06/LHDC-V5-Decoder](https://github.com/WillyBilly06/LHDC-V5-Decoder) (Apache-2.0; see [NOTICE.md](NOTICE.md) for Savitech codec licensing notes).
- **License**: Free software under the GNU GPL v3.0 or later; see [LICENSE](LICENSE). Third-party notices and corresponding source details live in [NOTICE.md](NOTICE.md), [SPL_SOURCE.md](SPL_SOURCE.md), and [licenses/](licenses/).

> [!WARNING]
> Do not redistribute generated `diskos_*.bin` images — they contain FiiO's root filesystem. Build them locally from official firmware and share the installer instead.
