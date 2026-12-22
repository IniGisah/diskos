# diskOS v1.9.0 Release Notes

**Base Upstream Version:** [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.3.0 (`af51045`)  
**Previous Version:** diskOS v1.8.0  
**Release Date:** 2026-12-22  
**Target Device:** FiiO Snowsky Disc (Ingenic X2000 SoC, Dual CS43131 Balanced DAC)

diskOS **v1.9.0** brings **FiiO Snowsky Disc V2.73** firmware support (alongside V2.09 / V2.28 / V2.40 / V2.57), selective **upstream diskOS 1.3.0** updates, a **30 / 60 FPS** rendering selector with interactive touch-following scrolling and Home transition snapshot freezing, **custom PNG icons** for installed apps, **Polish (`LANG_PL`)** localization, upgraded installer progress/safety, and ADB transport across developer scripts.

---

## Highlights

### 1. Snowsky Disc V2.73 Support & App Edition
* **V2.73 IPC & Now Playing (`ui/ipc.c`, `ui/main.c`):** Full `a202` / `06d5` IPC support, key-based Now Playing reply parsing with invalid-state refusal, and format reset on track change.
* **App Edition & Recovery (`ui/thirdparty_apps.c`, `app_pkg/diskos-app-run`, `payload/S97diskos_install`):** Safe App Edition launcher, V2.73 UI-only boot recovery, Bluetooth boot-off guard, `udhcpc` FIFO fix, and SD read-only remount protection.

### 2. 30 / 60 FPS Selector & Smooth Touch Motion
* **Interactive Scrolling & Frame Pipeline (`ui/motion.c`, `ui/touch_scroll.c`, `ui/disc_touch.c`, `ui/frame_clock.c`, `ui/frame_trace.c`, `ui/fb_pan.c`, `ui/screenmgr.c`):** Added touch-following scrolling, frame-clock pacing, and trace diagnostics.
* **Home Backdrop Snapshot (`ui/lv_conf.h`, `ui/screenmgr.c`):** Enabled `LV_USE_SNAPSHOT 1` to freeze Home into a single bitmap during 60 FPS transitions to Library and Player.
* **30 / 60 FPS Toggle:** Select 60 FPS for smoothness or 30 FPS to conserve battery.

### 3. Custom PNG App Icons & Removal Hint
* **Installed App Icons (`ui/apps.c`, `ui/thirdparty_apps.c`):** Decodes `icon=` or `<dir>/icon.png` via `custom_still_load()` with a 48×48 alpha-weighted box downscaler and fallback glyphs.
* **Long-Press Fix & Hint:** Switched tap handling to `LV_EVENT_SHORT_CLICKED` so releasing a long-press does not launch the app, and added the `"Long press an app to remove"` hint.

### 4. Selective Upstream v1.3.0 Sync & Polish (`LANG_PL`)
* **Media, Audio & UI Updates:** Ogg artwork, ReplayGain, MaxVol, Song Info diagnostics, `wifiscan` module, and updates to `albumwall`, `art`, `autoeq`, `books`, `charger_i2c`, `debug_ui`, `eqcustom`, `folderbrowser`, `library`, `lyrics`, `musicdb`, `playlistview`, `rowpool`, `scanner`, `search`, `settings`, `theme`, `upnext`, `weather`, and `wifi`.
* **Polish Localization (`LANG_PL`):** Added `LANG_PL` at the end of `i18n_lang_t`, regenerated translation tables, added `N_()`, and bundled `font_pl_{12,22,24,28,32}`.

### 5. Installer v1.9.0 & ADB Dev/OTA Tooling
* **Installer (`diskos_installer/basegate.py`, `diskos_installer/flasher.py`, `diskos_installer/gui.py`):** Added upgrade-path guidance (e.g., V2.57 → V2.73), verbose MB/percentage progress reporting, and marked `E320` as `nothing_written` pre-write safe.
* **Bluetooth Wrapper (`payload/bluealsa`, `app_pkg/diskos-app-run`):** Scans `/proc/*/exe` for lingering `bluealsa`/`bluealsa-custom` processes, adds `/tmp/diskos-app/bin/bluealsa-custom` lookup, runs custom binary via `/tmp/.diskos-bluealsa/bluealsa` symlink, and cleans up on exit.
* **Developer Scripts (`tools/diskos-deploy.sh`, `tools/diskos-ota-push.sh`, `tools/diskos-shot.sh`, `tools/diskos-touch.sh`):** Added `--adb` transport, cleared volatile `/tmp/.diskos_run` during V2.73 hot-reload deploys, and mirrored the 6 companion components in `diskos-ota-push.sh` without altering the signed OTA bundle.

---

## Upgrade Instructions

### In-App Over-the-Air (OTA) Update (Recommended for existing diskOS users)
If you are already running a build with the `IniGisah/diskos` OTA key (such as **v1.8.0**):
1. Connect your Disc to Wi-Fi.
2. Go to **Settings > Device > Update diskOS**.
3. Confirm download and installation of **v1.9.0**, then allow the trial boot to complete.

**Signed OTA Bundle (`v1.9.0`, 6 `diskos-ota-*` release assets):**
- **Manifest version / epoch:** `version=1.9.0`, `epoch=68`
- **`diskos-ota-mq_ui` size:** `8497472` bytes
- **`diskos-ota-mq_ui` SHA-256:** `a508ee49c12090463ac2b4e90b80a78ec4ecd0fb8e87d461bacae8349fc379d3`
- **Included assets:** `diskos-ota-mq_ui`, `diskos-ota-update.manifest`, `diskos-ota-update.manifest.sig`, `diskos-ota-keyauthz`, `diskos-ota-keyauthz.sig`, `diskos-ota-leafpub.pem`

### Full Flash / Fresh Install
Use the desktop **diskOS Installer** (Linux / macOS / Windows) with your official FiiO Snowsky Disc firmware ZIP (`V2.09`, `V2.28`, `V2.40`, `V2.57`, or `V2.73`) over mask-ROM USB. See the [Installation Guide](INSTALL.md).

---

## Credits & Acknowledgments

- **[b0hemia/diskos](https://github.com/b0hemia/diskos)** — Upstream diskOS project (GPL-3.0-or-later).
- **[olegantonyan/discfw](https://github.com/olegantonyan/discfw)** — Open-source Snowsky Disc firmware project (GPL-3.0-or-later), credited for the v7 `kseg0` SPI-NAND flasher writer (`flash/writer/`), SGM41513/CW2217 findings, AutoEQ parsing conventions, and exFAT `d_type` scanning ideas.
