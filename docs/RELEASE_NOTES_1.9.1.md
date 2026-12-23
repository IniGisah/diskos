# diskOS v1.9.1 Release Notes

**Base Upstream Version:** [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.3.0 (`af51045`)  
**Previous Version:** diskOS v1.9.0  
**Release Date:** 2026-12-23  
**Target Device:** FiiO Snowsky Disc (Ingenic X2000 SoC, Dual CS43131 Balanced DAC)

diskOS **v1.9.1** adds full-duplex **LHDC-V5** Bluetooth audio (`a2dp-source` TX + `a2dp-sink` RX, up to **192 kHz / 24-bit**), the **`bluealsa-cli` compatibility shim** for stock `mq_player`, standalone **`libfreeaptx` aptX / aptX-HD** decoder shims, automatic stale BlueALSA override cleanup on fresh USB flashes, and a dark screen-off backlight polling optimization.

---

## Highlights

### 1. Full-Duplex LHDC-V5 Bluetooth Audio (TX & RX)
* **LHDC-V5 Integration (`payload/bluealsa-custom`, `payload/bluealsa`, `build/build-bluealsa.sh`):** Integrated `LHDC-V5-Encoder` and `LHDC-V5-Decoder` (Apache-2.0) into `bluealsa-custom`, verified live on Snowsky Disc hardware:
  * **RX (`a2dp-sink`):** Up to **192 kHz / 24-bit (`S32_4LE`)** straight into the dual CS43131 DACs.
  * **TX (`a2dp-source`):** Defaults to **500 kbps (`LHDC_QUALITY_MID`)** for clean, stall-free playback within the controller's `mtu_write=679` link ceiling (with optional `/usr/data/bt_lhdc_quality` and `/usr/data/bt_lhdc_tx_rate` runtime overrides).
* **`bluealsa-cli` Compatibility Shim (`payload/bluealsa-cli`):** Intercepts `bluealsa-cli info` ahead of `/usr/bin/bluealsa-cli` via `PATH` and translates `Selected codec: LHDC-V5` to `LDAC` **only** when called by stock `mq_player`, leaving all other callers untouched.
* **UI Codec Support (`ui/screens.h`, `ui/bt_codec_observe.{c,h}`, `ui/bt_tx_logic.h`, `ui/bt_rx_logic.h`, `ui/bt_prepare.c`, `ui/bt.c`, `ui/modelock.c`):** Added `LHDC-V5` selection and status display for both TX and RX while preserving existing Low Latency codec indices.

### 2. Standalone aptX / aptX-HD Shims
* **`libaptx.so` / `libaptxHD.so` (`src/aptx-shim/`, `build/build-libaptx.sh`, `payload/libaptx.so`, `payload/libaptxHD.so`):** Added standalone `libfreeaptx`-backed shims preferred ahead of stock FFmpeg wrappers so aptX and aptX-HD decode reliably (stock `libavcodec.so.58` is built without aptX/aptX-HD decoders).

### 3. Fresh-Flash Override Cleanup & Installer Packaging
* **Stale BlueALSA Cleanup (`payload/S97diskos_install`):** Clears leftover dev-deploy BlueALSA overrides (`/usr/data/bluealsa`, `/usr/data/bluealsa-custom`, `/usr/data/bin/bluealsa-custom`, `/usr/data/bin/bluealsa-custom.bak`) when installing a newly flashed build (`installed=1`), preventing older pushed binaries from shadowing `/opt/diskos/bin/bluealsa*`. Ordinary reboots and `reset_history()`'s fail-closed contract remain untouched.
* **Installer & App Edition Packaging (`diskos_installer/`, `build/`, `app_pkg/diskos-app-run`, `tests/test_windows_release_inventory.py`):** Bundled `payload/bluealsa-cli` and synced `libaptx.so` / `libaptxHD.so` across release inventory checks.

### 4. Dark Screen-Off Power Optimization
* **Backlight Poll Skip (`ui/main.c`):** Skips the 4 Hz `/sys/class/backlight/backlight/brightness` sysfs read while `bl_state == 2` on IPC power-key firmware, reducing idle wakeups during dark screen-off.

### 5. Licensing & Documentation
* Added [Apache-2.0 LHDC-V5 license text](../licenses/Apache-2.0-LHDC-V5.txt) and updated [NOTICE.md](../NOTICE.md), [HARDWARE.md](HARDWARE.md), [COMMAND_MAP.md](COMMAND_MAP.md), [INSTALL.md](INSTALL.md), [PRIVACY.md](PRIVACY.md), [TOUR.md](TOUR.md), [README.md](../README.md), and [CHANGELOG.md](../CHANGELOG.md).

---

## Upgrade Instructions

> [!IMPORTANT]
> In-app Wi-Fi OTA updates only replace `mq_ui` — they do **not** update `bluealsa`, `bluealsa-custom`, `bluealsa-cli`, or `libaptx*.so`. To get full **LHDC-V5** support from **v1.9.0**, use a **USB flash** or the **App Edition** ZIP (`diskos-v273-app.zip`).

### Full Flash / Upgrade via USB Installer (Recommended)
Use the desktop **diskOS Installer** (Linux / macOS / Windows) with your official FiiO Snowsky Disc firmware ZIP (`V2.09`, `V2.28`, `V2.40`, `V2.57`, or `V2.73`) over mask-ROM USB. See the [Installation Guide](INSTALL.md).

### App Edition (V2.73)
`build/dist/diskos-v273-app.zip` bundles the updated `mq_ui`, `bluealsa`, `bluealsa-custom`, `bluealsa-cli`, `libaptx.so`, and `libaptxHD.so`.

*Note: After upgrading, if your phone still shows only LDAC/AAC from a cached endpoint list, forget and re-pair the Disc on the phone.*

---

## Credits & Acknowledgments

- **[WillyBilly06/LHDC-V5-Decoder](https://github.com/WillyBilly06/LHDC-V5-Decoder)** and **[WillyBilly06/LHDC-V5-Encoder](https://github.com/WillyBilly06/LHDC-V5-Encoder)** — Apache-2.0 LHDC-V5 codec implementations (see `NOTICE.md` regarding Savitech codec licensing).
- **[b0hemia/diskos](https://github.com/b0hemia/diskos)** — Upstream diskOS project (GPL-3.0-or-later).
