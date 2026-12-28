# diskOS v1.9.3 Release Notes

**Base Upstream Version:** [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.3.1 (`79a5683`)  
**Previous Version:** diskOS v1.9.1 (unreleased v1.9.2 changes are rolled into v1.9.3)  
**Release Date:** 2026-12-28  
**Target Device:** FiiO Snowsky Disc (Ingenic X2000 SoC, Dual CS43131 Balanced DAC)

diskOS **v1.9.3** rolls in the unreleased **v1.9.2** changes (**1% RX/TX Bluetooth battery reporting** and the **TX first-connect custom codec race fix**), integrates selective upstream **v1.3.1** fixes, adds **BT to USB DAC** output with hotplug replug recovery and persisted RX initial volume, fixes **LHDC-V5 RX** clipping, introduces **live Wi-Fi/Bluetooth connection indicators** with the `"Source"` → `"Mode"` rename, and adds **Custom EQ parametric/AutoEQ preview & timer-paced async import**.

---

## Highlights

### 1. BT to USB DAC with Hotplug Replug Recovery & RX Initial Volume
* **BT to USB DAC Output (`ui/modes.c`, `ui/modelock.{c,h}`, `ui/main.c`, `ui/ui.c`):** Routes incoming Bluetooth audio directly to an external USB DAC at up to **192 kHz** (sends `0818`, `0666 3`, `0642 5`, `0657 6` and persists `bt_rx_usb_out=1`), showing `· USB DAC` in the Bluetooth Receiver codec badge. Plain Bluetooth Receiving clears the flag and keeps the internal DAC route.
* **DAC Replug Recovery (`ui/modelock.{c,h}`, `ui/main.c`):** Handles IPC tip `0x0213` (removed) and `0x0212` (added) events via `bt_rx_usb_hotplug_notify()` with AVRCP `MediaPlayer1` fallback. Unplugging pauses the phone; replugging runs a background A2DP reconnect worker that restores the saved BlueALSA volume and resumes playback while keeping the sink and ACL link up.
* **RX Initial Volume Persistence (`payload/bluealsa`, `ui/modelock.c`, `tests/test_bt_codec.py`):** Injects `--initial-volume` in RX mode (defaulting to `48`, with runtime override via `/usr/data/bt_rx_init_vol`) so reconnections start at the expected level.

### 2. LHDC-V5 RX Clipping Attenuation & Deploy Tooling
* **LHDC-V5 RX Clipping & Shim Path Fix (`ed52928`):** Prepended shim library paths and attenuated LHDC-V5 RX output to eliminate clipping.
* **Deploy Script Updates (`tools/diskos-deploy.sh`):** Stages and pushes `libaptx*.so` shims and `bluealsa-cli` (`986468b`), and transports ADB remote commands `>= 900` chars via a temporary shell script to avoid truncation.

### 3. Live Wi-Fi & Bluetooth Connection Indicators + Mode Rename
* **3-State Radio Indicators (`ui/home.c`, `ui/quicksettings.c`, `ui/bt.c`, `ui/wifi.{c,h}`, `ui/ui.c`, `ui/main.c`, `ui/screens.h`, `ui/theme_kit.h`, `ui/theme_kits.c`):** Upgraded Home status bar, Quick Settings tiles, and the BT Receiver view to 3-state radio icons (off / on / connected with green dot).
* **Live Peer/SSID Snapshots & Quick Settings Bar:** Added `bt_is_connected()`, `bt_connected_name()`, and `wifi_connected_ssid()` snapshots, dynamic connected SSID/device captions, and a clickable bottom connection bar in Quick Settings.
* **`"Source"` → `"Mode"` Rename (`ui/modes.c`, `ui/npmenus.c`, `ui/quicksettings.c`, `ui/i18n/strings.tsv`, `ui/i18n_tables.c`):** Updated the navigation header, Quick Settings tile, Now Playing hub rows, and all 11 localization tables.

### 4. Custom EQ Parametric / AutoEQ Preview & Async Import
* **Parametric Curve Preview (`ui/musicdb.{c,h}`, `ui/eqcustom.c`):** Added `mdb_get_peq_param_view()` as a display-only reader for parametric PEQ slots, showing fractional dB gains and real band frequency labels on the Custom EQ screen.
* **Timer-Paced Async Import (`ui/eqcustom.c`, `ui/tests/autoeq_test.c`):** Runs AutoEQ imports asynchronously via timer-paced frames on `fw_peq_band_edit()` firmwares, fixes slot selector and import list single-line truncation height, and adds a squig.link CRLF export unit test.

### 5. Selective Upstream v1.3.1 (`79a5683`) Sync
* Merged per-device Bluetooth volume persistence on V2.73, safer shutdown over Bluetooth with immediate card/USB trouble cancellation, Resume Playback position preservation at power-off/restart, Wi-Fi startup and symbol fixes, Opus folder playback, Back swipe up one folder, flash chip ID/status rule checks, and the Windows V2.73 firmware download fix.

### 6. 1% RX/TX Bluetooth Battery Reporting & TX First-Connect Codec Fix (from v1.9.2)
* **RX Battery Reporting (Disc → Phone, 1% precision) (`payload/bluealsa-custom`, `payload/bluealsa`):** Added `sysfs_battery_poll()` (reads `/sys/class/power_supply/cw221X-bat/capacity` with fallback every 15s) and HFP 1.7 `AT+BIND` / `AT+BIEV=2,<0-100>` support (keeping clamped `+IPHONEACCEV` 10% steps as fallback). Rewrites RX `-p hfp-ag` / `--profile=hfp-ag` to `--profile=hfp-hf`.
* **TX Battery Reporting (TWS/Headphones → Disc) (`payload/bluealsa`, `ui/bt_tx_logic.h`, `ui/bt.c`):** Injects `--profile=hfp-ag` in TX mode when unset, added AG-side `+BIND` / `+BIEV` handlers in `bluealsa-custom`, added `bt_tx_parse_dbus_battery()` (`org.bluealsa.RFCOMM1` `Battery` with `org.bluez.Battery1` `Percentage` fallback), enlarged `g_inf.cmd` to 1024 bytes, and displayed live battery % in `SCR_BT_INFO` and device list subtitles.
* **TX First-Connect Custom Codec Sequencing Fix (`LHDC-V5` / `aptX` / `aptX-HD`) (`ui/bt_prepare.c`, `ui/bt.c`):** Sends `06b3=0` first on initial connect so `mq_player` leaves the wired DAC, waits up to 1200 ms in `BP_VERIFY` to catch `mq_player`'s late `SelectCodec`, and re-applies the selected custom codec via `bluealsa-cli` (up to 2 retries) without clobbering it back to `SBC`/`AAC`. Live reconfig skips `06b3` for codecs `> 4`.

---

## Upgrade Instructions

> [!IMPORTANT]
> In-app Wi-Fi OTA updates only replace `mq_ui` — they do **not** update `payload/bluealsa`, `bluealsa-custom`, `bluealsa-cli`, or `libaptx*.so`. To get the updated `bluealsa` `--initial-volume` wrapper and LHDC-V5 RX clipping attenuation, use a **USB flash** or the **App Edition** ZIP (`diskos-v273-app.zip`).

### Full Flash / Upgrade via USB Installer (Recommended)
Use the desktop **diskOS Installer** (Linux / macOS / Windows) with your official FiiO Snowsky Disc firmware ZIP (`V2.09`, `V2.28`, `V2.40`, `V2.57`, or `V2.73`) over mask-ROM USB. See the [Installation Guide](INSTALL.md).

### App Edition (V2.73)
`build/dist/diskos-v273-app.zip` bundles the updated `mq_ui`, `bluealsa`, `bluealsa-custom`, `bluealsa-cli`, `libaptx.so`, and `libaptxHD.so`.

---

## Credits & Acknowledgments

- **[b0hemia/diskos](https://github.com/b0hemia/diskos)** — Upstream diskOS project (GPL-3.0-or-later).
