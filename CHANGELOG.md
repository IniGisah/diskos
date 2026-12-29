# Changelog

All notable changes to diskOS are documented here.

Entries follow the Keep a Changelog format, with Added, Changed, and Fixed categories where applicable.

## [1.9.4] - 2026-12-29

Battery-life, rendering-efficiency, and cold-boot reliability release. Cuts dark-screen `mq_ui` CPU by **93.5%**, drops total dual-core SoC CPU during 4.4 mm local playback by **68%**, fixes stuck Bluetooth discovery and D-Bus churn on V2.73, enables Wi-Fi Fast Power Save (`wl PM=2`), speeds up software rendering with `-march=mips32r2` and draw `-O2` (**−303 KB** binary, **+36%** splash FPS), and improves cold-boot startup.

### Changed

- **Wi-Fi Fast Power Save, ARP Offload & `wifi_worker` Efficiency** (`ui/wifi.c`, `ui/wifi_logic.h`, `ui/tests/wifi_test.c`): Enabled `wl PM=2` (Fast PS) once DHCP settles (≥ 5 s) both lit-idle and dark, with adaptive `pm2_sleep_ret` (`200 ms` lit/active, `50 ms` dark-idle), hardware ARP offload (`wl arpoe 1; wl arp_ol 0xf`), and periodic `wl PM` / `wl arpoe` drift checks. Removed unsupported `wl mpc 1`, added `wifi_net_active` gating (WebUI/AirPlay/Cast), added a 1-file `wifi_proc_alive()` fast path eliminating 5 s full `/proc` scans, and stretched dark health/wait polling from `5 s` to `30 s`.
- **Dark-Mode Deep Idle** (`ui/main.c`, `ui/ipc.c`, `ui/ipc.h`, `ui/power.c`, `ui/folderbrowser.c`, `ui/albumwall.c`, `ui/upnext.c`, `ui/usage.c`, `ui/screens.h`): Paused hidden/dark timers (`folderbrowser`/`albumwall` 150 ms letter-hint, `upnext` 1 s watch, `usage` 5 s poll, unused `g_t_lastfm`), suppressed routine `a103` `UI_WAKE_IPC|UI_WAKE_STILL` wakes while dark (`ipc_set_dark()`), relaxed dark sleep cap (`500 ms` → `3000 ms`) and Local-mode USB check (`1000 ms` → `3000 ms`), and backed off `localplayer_workmode_cb` to `5000 ms` once `done_gen == gen`. Kept `g_t_status` (3 s) running as the CS43131 I2C3 freeze guard.
- **Screen-On Compiler & Renderer Optimization** (`ui/Makefile`, `ui/frame_clock.c`, `ui/frame_clock.h`, `ui/main.c`): Enabled `-march=mips32r2` across `CFLAGS`, `SQLITE_FLAGS`, `diskos-bootprobe`, and `diskos-artdec` (omitting `-mmsa` due to `-mfp32` toolchain libs) plus target-specific `-O2` for `lvgl/src/draw/sw/*` and `saver.o` (**−303 KB** stripped binary, splash **+36% FPS**). Added dynamic passive FPS (`frame_clock_set_power_state()` / `frame_clock_sync_rate()`: full 60/30 FPS during touch + `600 ms` hold, stepping down to `30 FPS` lit passive / `20 FPS` dimmed screensaver), slowed `g_t_art` fallback period (`120 ms` → `500 ms`), and relaxed lit/dim idle sleep cap (`33 ms` → `250 ms`) with explicit `g_pwr_press_t0` and USB DAC deadlines.
- **Rootfs V2.73 `fiio_init.sh` Polling Reduction** (`diskos_installer/imagebuild.py`, `tests/test_image_edits.py`): Updated `wait_for_app_request()` to sleep `usleep 500000` (decrementing by 5) when `checks_left >= 5`, reducing idle shell polling from `10 Hz` to `2 Hz` while preserving exact wait intervals and `<= 500 ms` app-launch latency (takes effect on next USB rootfs flash).
- **Documentation & Tour Screenshots** (`README.md`, `docs/TOUR.md`, `docs/tour/*.png`): Reworked `README.md` for end-user readability (`8958d2b`), refreshed Tour screenshots (`apps.png`, `battery-dial.png`, `equalizer.png`, `quick-settings.png`), added new screenshots (`autoeq-settings.png`, `bt-tx-lhdc.png`, `home-custom-wallpaper.png`), updated `docs/TOUR.md`, and further improved `README.md` readability (`f6ffbd1`).
- **Version Bump to 1.9.4** (`ui/version.h`, `diskos_installer/__init__.py`, `README.md`, `docs/`): Bumped version to `1.9.4`, rebuilt `payload/mq_ui`, `payload/mq_ui.manifest`, `payload/diskos-artdec`, and `build/dist/diskos-v273-app.zip`.

### Fixed

- **Bluetooth Stuck Discovery & D-Bus Churn on V2.73** (`ui/bt.c`, `ui/screens.h`, `ui/radio_monitor.c`, `ui/names_reset.c`): Stopped stock V2.73 `mq_player`'s always-on BLE/BT `StartDiscovery` session via IPC `06b5000C0000` (`bt_player_stop_discovery()`), dropped `ObjectManager` from `names_reset.c`'s `dbus-monitor`, and filtered BLE advertisement/RSSI churn so nearby beacons do not wake `mq_ui` (`uart0` / `bthostwake` IRQs dropped to `0.0/s`).
- **First-Try Bluetooth Auto-Connect Audio Routing** (`ui/bt.c`): Added `found` to `bt_autoroute_poll_cb()`'s timer-resume guard and added an 8 s `g_autoroute_grace` retry window (4 × 2 s polls) after real `changed` events so first-try A2DP connections route automatically even if `ui_route_bt_automatic()` defers or `PCMAdded` races `Connected=true`.
- **Linux 4.4 MIPS Pthread FPU Delay-Slot `SIGSEGV` (Cold-Boot Blank Splash)** (`ui/main.c`): Enabled `personality(p | READ_IMPLIES_EXEC)` under `#ifdef __mips__` before spawning threads in `main()`. On stock kernel 4.4.94, `mips_dsemul()` writes FPU branch delay-slot trampolines to `sp - 16`, which faulted with `SIGSEGV` on musl `pthread_create()`'s non-executable (`rw-p`) worker stacks (e.g., `sd_cold_mount_allowed()` on `coldplug_thread` right after frame 0 of the boot splash, and any pthread calling FP branches in `libm`/`libc`). Keeps `-march=mips32r2` and software-draw `-O2` enabled.
- **Cold-Boot Local-RTC `+TZ` Offset (`rtc_load_fast`)** (`ui/main.c`, `ui/settings.c`, `ui/tests/v130_test.c`): Fixed a reboot clock jump by the local timezone offset (e.g., `+7h` in WIB: `15:06` → `22:06`). Because this firmware stores `/dev/rtc0` in local time while kernel `CONFIG_RTC_HCTOSYS` loads it as UTC at boot (and `S01time_correct` forces `>= 2026` if unset), `time(NULL) >= 1600000000` is already true before `mq_ui` starts, causing `rtc_load_fast()` to skip conversion. Now gated by a tmpfs marker (`/tmp/.diskos_rtc_loaded`) so `rtc_load_fast()` runs once per boot, calls `tzset()` before `mktime()`, sets kernel `sys_tz` via `settimeofday(&tv, &tz)`, and unlinks the marker after `tz_install()`'s `hwclock -w` while later same-boot UI launches preserve NTP-corrected time.
- **Cold-Boot Startup Speed & Reliability** (`ui/charger_i2c.c`, `ui/main.c`, `ui/power.c`, `ui/settings.c`): Eliminated the cold-boot `"Player didn't respond"` warning by gating `charger_tick()` IPC sync on `ipc_confirmed_snapshot()` using `ipc_send_automatic()` (and probe-only in `charger_cleanup()`), deferring `CHARGE_PROTECT` clearing via `charge_protect_takeover()` in `power_tick()` instead of synchronous `power_apply_charge(0)` before `ipc_start()`, and suppressing sticky error toasts during the boot splash. Loaded `/dev/rtc0` directly via `RTC_RD_TIME` before `theme_init()` so Auto appearance picks the right light/dark variant on cold boot (with `hwclock_load_async()` fallback). Sped up startup by removing redundant pre-splash render and shell spawns, deferring `.m4b` book migration, speeding up cold-boot `0202` probes to `250 ms` (stopping on first RX), and guarding the `LIGHT_LEVEL` SQL update (`600c93c`).

## [1.9.3] - 2026-12-28

Patch release incorporating selective upstream `v1.3.1` (`79a5683`) fixes, **BT to USB DAC** hotplug replug recovery and RX initial volume persistence, live **Wi-Fi/Bluetooth connection indicators** with the `"Source"` → `"Mode"` rename, and **Custom EQ parametric/AutoEQ preview & async import**.

### Added

- **BT to USB DAC (phone -> Bluetooth receiving -> external USB DAC)** (`ui/modes.c`, `ui/main.c`, `ui/modes.h`, `ui/screens.h`, `ui/modelock.c`, `ui/ui.c`, `docs/COMMAND_MAP.md`, `docs/HARDWARE.md`): New Mode row sends `0818`, `0666 3` (out_dev USB_HOST), `0642 5` (DWC2 host + 5V VBUS), `0657 6` (BT sink), and persists `bt_rx_usb_out=1`. Plain Bluetooth Receiving clears the flag and keeps the internal DAC route. BT receiving view shows `· USB DAC` in the codec badge. Verified on V2.73 hardware: phone -> Bluetooth -> USB DAC playback works at 192 kHz. **DAC replug recovery**: when the DAC is unplugged, diskOS pauses the phone; when it returns, diskOS reconnects the phone A2DP profile and resumes playback so `mq_player` opens the new USB PCM. The Bluetooth sink and the phone ACL link stay up during recovery.
- **BT to USB DAC Hotplug Recovery & RX Initial Volume Persistence** (`payload/bluealsa`, `ui/modelock.c`, `ui/modelock.h`, `ui/main.c`, `tests/test_bt_codec.py`): Added `--initial-volume` wrapper injection (default `48`, runtime override via `/usr/data/bt_rx_init_vol`), IPC tip `0x0213`/`0x0212` USB DAC hotplug notifications (`bt_rx_usb_hotplug_notify()`), AVRCP `MediaPlayer1` fallback, and a background A2DP reconnect worker that restores the saved BlueALSA volume.
- **Live Wi-Fi & Bluetooth Connection Indicators** (`ui/home.c`, `ui/quicksettings.c`, `ui/bt.c`, `ui/wifi.c`, `ui/wifi.h`, `ui/ui.c`, `ui/main.c`, `ui/screens.h`, `ui/theme_kit.h`, `ui/theme_kits.c`): Upgraded Home status bar, Quick Settings tiles, and BT Receiver view to 3-state radio icons (off / on / connected with green dot), added `bt_is_connected()`, `bt_connected_name()`, and `wifi_connected_ssid()` snapshots, dynamic connected SSID/device captions, and a clickable bottom connection bar in Quick Settings.
- **Custom EQ Parametric / AutoEQ Preview & Async Import** (`ui/musicdb.h`, `ui/musicdb.c`, `ui/eqcustom.c`, `ui/tests/autoeq_test.c`): Added `mdb_get_peq_param_view()` display-only reader for parametric slots, fractional dB gain and real band frequency label previews, timer-paced non-blocking AutoEQ import on `fw_peq_band_edit()` firmwares, and a squig.link CRLF export unit test.

### Changed

- **Selective Upstream v1.3.1 (`79a5683`) Sync**: Merged per-device Bluetooth volume persistence on V2.73, safer shutdown over Bluetooth with immediate card/USB trouble cancellation, Resume Playback position preservation at power-off/restart, Wi-Fi startup and symbol fixes, Opus folder playback, Back swipe up one folder, flash chip ID/status rule checks, and the Windows V2.73 firmware download fix.
- **Rename `"Source"` to `"Mode"`** (`ui/modes.c`, `ui/npmenus.c`, `ui/quicksettings.c`, `ui/i18n/strings.tsv`, `ui/i18n_tables.c`): Updated navigation header, Quick Settings tile, Now Playing hub rows, and all 11 localization tables.
- **Deploy Tooling** (`tools/diskos-deploy.sh`): Staged and pushed `libaptx*.so` shims and `bluealsa-cli` (`986468b`) and transported ADB remote commands `>= 900` chars via a temporary shell script to avoid truncation.
- **Version Bump to 1.9.3** (`ui/version.h`, `diskos_installer/__init__.py`, `README.md`, `docs/`): Bumped version to `1.9.3` and rebuilt `payload/mq_ui`, `payload/mq_ui.manifest`, and `build/dist/diskos-v273-app.zip`.

### Fixed

- **LHDC-V5 RX Clipping & Shim Library Path Ordering** (`ed52928`): Prepended shim library paths and attenuated LHDC-V5 RX output to eliminate clipping.
- **Custom EQ Label Clipping** (`ui/eqcustom.c`): Adjusted slot selector dimensions and import list label height for clean single-line truncation.

## [1.9.2] - 2026-12-23

Patch release adding **1% RX/TX Bluetooth battery reporting** (`HFP 1.7` HF Indicators with `+IPHONEACCEV` fallback) and fixing the **first-connect TX `LHDC-V5` race condition** against `mq_player`'s async `SelectCodec`.

### Added

- **RX Battery Reporting (Disc → Phone, 1% precision)** (`payload/bluealsa-custom`, `payload/bluealsa`): Added `sysfs_battery_poll()` (reads `/sys/class/power_supply/cw221X-bat/capacity` with fallback every 15s) and HFP 1.7 `AT+BIND` / `AT+BIEV=2,<0-100>` support (keeping clamped `+IPHONEACCEV` 10% steps as fallback). Rewrites `-p hfp-ag` / `--profile=hfp-ag` to `--profile=hfp-hf` in RX mode.
- **TX Battery Reporting (TWS/Headphones → Disc)** (`payload/bluealsa`, `ui/bt_tx_logic.h`, `ui/bt.c`): Injects `--profile=hfp-ag` in TX mode when unset, added AG-side `+BIND` / `+BIEV` handlers in `bluealsa-custom`, added `bt_tx_parse_dbus_battery()` (`org.bluealsa.RFCOMM1` `Battery` with `org.bluez.Battery1` `Percentage` fallback), enlarged `g_inf.cmd` to 1024 bytes, and displayed battery % in `SCR_BT_INFO` and device list subtitles.
- **Unit Tests** (`ui/tests/bt_test.c`, `tests/test_bt_codec.py`): Added `test_tx_dbus_battery_parse()`, `test_bp_prepare_lhdc_skips_06b3()`, `test_bp_prepare_lhdc_initial_route_applies_after_06b3()`, and updated wrapper TX/RX HFP profile isolation assertions.

### Fixed

- **TX First-Connect Custom Codec Race (`LHDC-V5` / `aptX` / `aptX-HD`)** (`ui/bt_prepare.c`, `ui/bt.c`): Sends `06b3=0` first on initial connect so `mq_player` leaves the wired DAC, waits up to 1200 ms in `BP_VERIFY` to catch `mq_player`'s late `SelectCodec`, and re-applies the selected custom codec via `bluealsa-cli` (up to 2 retries) without sending a second `06b3`. Live reconfig skips `06b3` for codecs `> 4`.

### Changed

- **Version Bump to 1.9.2** (`ui/version.h`, `diskos_installer/__init__.py`, `README.md`, `docs/`): Bumped version to `1.9.2` and rebuilt `payload/mq_ui`, `payload/mq_ui.manifest`, and `build/dist/diskos-v273-app.zip`.

## [1.9.1] - 2026-12-23

Patch release adding full-duplex **LHDC-V5** Bluetooth audio (`a2dp-source` TX + `a2dp-sink` RX, up to **192 kHz / 24-bit**) along with the `bluealsa-cli` compatibility shim and updated UI, installer, and App Edition packaging.

### Added

- **LHDC-V5 Full-Duplex Bluetooth Audio** (`payload/bluealsa-custom`, `payload/bluealsa`, `build/build-bluealsa.sh`): Integrated `LHDC-V5-Encoder` and `LHDC-V5-Decoder` (Apache-2.0) with RX up to 192 kHz / `S32_4LE` and TX defaulting to 500 kbps (`LHDC_QUALITY_MID`), verified live on Snowsky Disc hardware (with optional `/usr/data/bt_lhdc_quality` and `/usr/data/bt_lhdc_tx_rate` overrides).
- **`bluealsa-cli` Compatibility Shim** (`payload/bluealsa-cli`): Intercepts `bluealsa-cli info` ahead of `/usr/bin/bluealsa-cli` via `PATH` and translates `Selected codec: LHDC-V5` to `LDAC` only for `mq_player` so stock firmware accepts LHDC-V5 RX streams while leaving all other callers untouched.
- **UI LHDC-V5 Codec Support** (`ui/screens.h`, `ui/bt_codec_observe.h`, `ui/bt_codec_observe.c`, `ui/bt_tx_logic.h`, `ui/bt_rx_logic.h`, `ui/bt_prepare.c`, `ui/bt.c`, `ui/modelock.c`, `ui/tests/bt_test.c`): Added `LHDC-V5` codec selection and status display for both TX and RX while preserving existing Low Latency codec indices.
- **Licensing & Docs** (`licenses/Apache-2.0-LHDC-V5.txt`, `NOTICE.md`, `docs/HARDWARE.md`, `docs/COMMAND_MAP.md`): Added Apache-2.0 license text for LHDC-V5 encoder/decoder and updated attribution and technical references.

### Changed

- **Installer & App Edition Packaging** (`diskos_installer/imagebuild.py`, `diskos_installer/__main__.py`, `build/build-app-pkg.sh`, `app_pkg/diskos-app-run`, `build/stage-release.sh`, `build/verify_git_blobs.py`, `tests/test_windows_release_inventory.py`): Bundled `payload/bluealsa-cli` alongside `bluealsa` and `bluealsa-custom`.
- **Version Bump to 1.9.1** (`ui/version.h`, `diskos_installer/__init__.py`, `README.md`, `docs/`): Bumped release version to `1.9.1` and rebuilt `payload/mq_ui`, `payload/mq_ui.manifest`, and `build/dist/diskos-v273-app.zip`.

## [1.9.0] - 2026-12-22

Major release adding **FiiO Snowsky Disc V2.73** firmware support (alongside V2.09 / V2.28 / V2.40 / V2.57), selective **upstream diskOS 1.3.0** (`af51045`) updates, a **30 / 60 FPS** rendering selector with interactive touch-following scrolling and Home transition snapshot freezing, **custom PNG icons** for installed apps, **Polish (`LANG_PL`)** localization, upgraded installer progress/safety, and ADB transport across developer scripts.

### Added

- **Snowsky Disc V2.73 Support & App Edition** (`ui/ipc.c`, `ui/main.c`, `ui/thirdparty_apps.c`, `app_pkg/diskos-app-run`): Added V2.73 `a202` / `06d5` IPC support, key-based Now Playing reply parsing with invalid-state refusal, format reset on track change, mode-switching fixes, storage guard, and safe App Edition launcher.
- **30 / 60 FPS Selector & Smooth Touch/Motion Pipeline** (`ui/motion.c`, `ui/touch_scroll.c`, `ui/disc_touch.c`, `ui/frame_clock.c`, `ui/frame_trace.c`, `ui/fb_pan.c`, `ui/screenmgr.c`, `ui/lv_conf.h`): Added interactive touch-following scrolling, frame-pacing and trace diagnostics, `LV_USE_SNAPSHOT 1` backdrop freezing for smooth Home → Library/Player transitions at 60 FPS, and a user-selectable 30/60 FPS mode (30 FPS targeted for lower battery draw).
- **Custom PNG App Icons & Removal Hint** (`ui/apps.c`, `ui/thirdparty_apps.c`): Decodes `icon=` or `<dir>/icon.png` via `custom_still_load()` with a 48×48 alpha-weighted box downscaler and fallback glyphs, handles long-press cleanly via `LV_EVENT_SHORT_CLICKED`, and displays `"Long press an app to remove"`.
- **Polish Localization (`LANG_PL`)** (`ui/i18n.h`, `ui/i18n/strings.tsv`, `ui/i18n_tables.c`, `ui/tools/generate_i18n.py`, `ui/fonts_intl.h`, `ui/font_pl_*.c`): Added `LANG_PL` at the end of `i18n_lang_t` (preserving saved config indices), regenerated translation tables, added `N_()` marker macro, and bundled `font_pl_{12,22,24,28,32}`.
- **Selective Upstream diskOS 1.3.0 Sync** (`ui/`): Added Ogg artwork, ReplayGain, MaxVol, Song Info diagnostics, `wifiscan` module, and updated `albumwall`, `art`, `autoeq`, `books`, `charger_i2c`, `debug_ui`, `eqcustom`, `folderbrowser`, `library`, `lyrics`, `musicdb`, `playlistview`, `rowpool`, `scanner`, `search`, `settings`, `theme`, `upnext`, `weather`, and `wifi`.
- **Installer Upgrade Steps & Verbose Progress** (`diskos_installer/basegate.py`, `diskos_installer/flasher.py`, `diskos_installer/gui.py`, `tests/test_flasher_v7.py`): Added firmware upgrade-path steps (e.g., V2.57 → V2.73), verbose MB/percentage progress output during flashing, and marked `E320` as `nothing_written` pre-write safe.
- **ADB Support Across Dev & OTA Scripts** (`tools/diskos-deploy.sh`, `tools/diskos-ota-push.sh`, `tools/diskos-shot.sh`, `tools/diskos-touch.sh`, `tools/README.md`): Added `--adb` transport support across developer scripts and mirrored the 6 companion deploy components in `diskos-ota-push.sh` without modifying the signed `mq_ui` OTA bundle.
- **Host Unit Tests** (`ui/tests/motion_test.c`, `ui/tests/thirdparty_apps_test.c`, `ui/tests/v130_test.c`, `ui/tests/wifiscan_test.c`, `ui/tests/autoeq_test.c`, `ui/tests/charger_test.c`): Expanded C unit tests alongside updated Python test suites (`tests/test_bt_codec.py`, `tests/test_flasher_v7.py`).

### Changed

- **Payload & Boot Hardening** (`payload/diskos-rmguard`, `payload/diskos-verify.sh`, `payload/S97diskos_install`, `payload/diskos-artdec`, `payload/mq_ui`, `payload/mq_ui.manifest`): Updated payload verification/recovery scripts and refreshed `payload/mq_ui` (MD5 `0e884c00808433bde7dde92de726c091`, SHA-256 `a508ee49c12090463ac2b4e90b80a78ec4ecd0fb8e87d461bacae8349fc379d3`).
- **Version Bump to 1.9.0** (`ui/version.h`, `diskos_installer/__init__.py`, `README.md`, `docs/`): Bumped release version to `1.9.0` and updated docs to reflect upstream `1.3.0` and stock `V2.73` support.

### Fixed

- **Bluetooth `bluealsa` Wrapper Cleanup & App Edition Lookup** (`payload/bluealsa`, `app_pkg/diskos-app-run`, `tests/test_bt_codec.py`): Scans `/proc/*/exe` for lingering `bluealsa`/`bluealsa-custom` processes, checks `/tmp/diskos-app/bin/bluealsa-custom`, execs custom binary via `/tmp/.diskos-bluealsa/bluealsa` symlink, and cleans up `/tmp/.diskos-bluealsa` on exit.
- **Reliability Guards** (`ddb4fc0`): Ported Bluetooth boot-off guard, `udhcpc` FIFO handling, SD read-only remount protection, and V2.73 UI-only boot recovery.
- **V2.73 Hot-Reload Deploy Fallback** (`tools/diskos-deploy.sh`): Clears volatile `/tmp/.diskos_run` before bouncing `mq_player` so dev deploys run `/usr/data/mq_ui` instead of silently falling back to the older flashed `/opt/diskos/mq_ui`.

## [1.8.0] - 2026-12-16

Feature release adding hardware SGM41513/CW2217 battery charge control and live mA telemetry, AutoEQ `.txt` import with per-device Bluetooth and per-jack wired EQ profiles, 3.5mm/4.4mm jack detection, manual internet NTP clock sync, idle power optimizations for Wi-Fi/BT/exFAT scanning, and updated hardware/RE documentation. Incorporates SGM41513/CW2217 register research, AutoEQ parsing conventions, and exFAT `d_type` scanning ideas from [olegantonyan/discfw](https://github.com/olegantonyan/discfw) (GPL-3.0-or-later), verified against live V2.57 hardware. The mask-ROM NAND flasher writer (`flash/writer/`) is adapted from discfw's `flasher-app/writer/`; see `NOTICE.md`.

### Added

- **Hardware Charger Control & Live Battery Current** (`ui/charger_i2c.c`, `ui/power.c`, `ui/settings.c`, `ui/usage.c`, `ui/system.c`): Added SGM41513 (`i2c-2` `0x1a`) charge limit (60%/80%/85%/90%/95%/Off) with 5% hysteresis, "Charge to 100% Once", charge current limit, battery temp cutoff, and CW2217 (`i2c-2` `0x64`) live signed mA telemetry in Battery Usage History and Device Info.
- **AutoEQ Importer & Per-Device / Per-Jack EQ** (`ui/autoeq.c`, `ui/eqcustom.c`, `ui/main.c`): Imports ParametricEQ/FixedBandEQ `.txt` files from `/tmp/sdcard/EQ` into custom PEQ slots with a shelf-filter warning dialog (Skip / Approximate / Cancel), persists custom slot names, and automatically switches EQ presets across Bluetooth MACs and wired jacks (`WIRED_35` / `WIRED_44` / `WIRED`).
- **3.5mm & 4.4mm Jack Detection** (`ui/jack_detect.c`, `ui/home.c`, `ui/system.c`, `ui/main.c`): Polls verified kernel `/dev/gpio` (`pb20`) and `/dev/jz_adc_aux_2` with debounced hysteresis alongside `mq_player`, shows `3.5` / `4.4` on the Home status bar, reports `Audio Jack` in Device Info, and triggers per-jack EQ restoration on plug/unplug.
- **Manual Internet Time Sync** (`ui/settings.c`): Added non-blocking **Sync Time Now** under **Settings > Device > Language and clock** using IPv4 single-sample `ntpdate` probes and persisting synced time to `/dev/rtc0`.
- **Host Unit Tests** (`ui/tests/charger_test.c`, `ui/tests/autoeq_test.c`, `ui/tests/jack_test.c`, `ui/tests/usage_test.c`): Added deterministic ASan+UBSan suites for charger policy/I2C conversion, AutoEQ parsing/formatting, jack debounce/ADC thresholds, and Battery Usage History day resolution.

### Changed

- **Bluetooth TX Power & Inquiry Optimization** (`ui/bt.c`, `ui/main.c`): Switched Bluetooth TX mode to page-scan-only (`pscan`, `Discoverable=false`) and prefers BR/EDR discovery filtering with fallback.
- **Wi-Fi Minimum Power Consumption & BT PM** (`ui/wifi.c`, `ui/wifi_logic.h`): Enabled Broadcom `wl mpc 1` and keeps `wl PM 2` during active Bluetooth audio.
- **Faster exFAT Library Scanning** (`ui/scanner.c`): Classifies directory entries using `d_type` before calling `lstat()`.
- **Verified Hardware & RE Docs** (`docs/HARDWARE.md`, `docs/RE_CATALOGUE.md`): Corrected CS43131 count to verified dual DACs (`3-0030` `/dev/cs43131` and `3-0032` `/dev/cs43131c`) and documented SGM41513/CW2217 I2C registers, jack detection ioctls, and V2.57 `mq_player` peaking-only PEQ biquad findings.

### Fixed

- **Battery Usage History When Clock Unset** (`ui/usage.c`, `ui/usage_logic.h`, `ui/main.c`): Shows saved history days with a `"Clock unset"` indicator instead of an empty dial when system time is `< 1600000000`, records the first sample immediately once the clock is set, recognizes CW2217 CV-phase charging current, and guards `hwclock -w` from overwriting the RTC with an unset 2020 clock.
- **Bluetooth TX Discoverable Leak After `06c1`** (`ui/bt.c`, `ui/main.c`): Re-enforces `Discoverable=false` and `hciconfig hci0 pscan` after stock `mq_player` `06c1` initialization in TX mode.
- **Linux CI Static SquashFS Build** (`build/build-squashfs-static.sh`, `tests/test_squashfs_build.py`): Prefers bundled `corresponding-source/linux-squashfs-musl/` tarballs and uses GitHub's `madler/zlib` release mirror as fallback when `zlib.net` returns HTML.

## [1.7.1] - 2026-11-27

Maintenance release fixing Wi-Fi DHCP lease deadlocks and Broadcom power management, A2DP Bluetooth TX/RX state switching, codec sync, and Bluetooth Receiver (Mode 2) readiness and handoff reliability, pointing in-app **Update diskOS** to `IniGisah/diskos`, and expanding Wi-Fi and host unit tests.

### Added

- **On-Screen Keyboard Password Visibility Toggle** (`ui/kbinput.c`): Eye toggle button between Cancel and Save in password mode with a 1200ms character preview window.
- **Wi-Fi UI Expansion & Host Unit Tests** (`ui/wifi.c`, `ui/wifi_logic.h`, `ui/tests/wifi_test.c`): Hidden-network join, disconnect, saved-network connect, change-password flow, scrollable network details screen (`SCR_WIFI_INFO`), rescan spinner feedback, and deterministic host unit tests for DHCP lease transitions and Broadcom PM policy.
- **OTA Release Tooling & Host Bluetooth Tests** (`tools/diskos-ota-release.sh`, `ui/tests/bt_test.c`, `ui/tests/avrcp_test.c`): Added signed 6-asset GitHub OTA bundle generator/verifier (`diskos-ota-*`), `bt_tx_logic.h`/`bt_rx_logic.h`/`bt_avrcp_proto.h`, and deterministic host C tests for A2DP codec/prepare state and AVRCP IPC suppression.

### Changed

- **In-App OTA Update Source** (`ui/ota.h`, `ui/system.h`, `ui/system.c`, `ui/i18n/strings.tsv`): Pointed **Update diskOS** checks and downloads from upstream to `IniGisah/diskos`.
- **Clean Exit from Bluetooth Receiving** (`ui/main.c`, `ui/bt.c`): Switching from Bluetooth Receiving (Mode 2) back to Local Playback or other sources no longer auto-restores Bluetooth TX output, leaving Bluetooth off until re-enabled by the user.

### Fixed

- **Wi-Fi DHCP Lease Deadlocks & Broadcom AP6212 Power Management** (`ui/wifi_logic.h`, `ui/wifi.c`, `ui/main.c`): Extracted deterministic DHCP lease state machine to avoid `udhcpc` `SIGUSR2` deadlocks when `wlan0` has no IP, preserve valid boot IPs, enforce a single `udhcpc` instance, and apply Broadcom PM 2 only when screen is dark, idle, and lease-settled.
- **Bluetooth TX State Switching, Codec Sync & Route Cleanup** (`ui/bt.c`, `ui/bt_prepare.c`, `ui/bt_prepare.h`, `ui/main.c`, `ui/screens.h`, `ui/bt_codec_observe.c`): Replaced racing async shell teardown with synchronous `rfkill` resets and two-stage `mq_player` `06c1` bring-up, fixed `bt_prepare` route/codec verification stalls with immediate live codec propagation to `SCR_BT`, and paused local playback cleanly via `ui_route_analog_pause()` when Bluetooth is turned off or drops while playing.
- **Bluetooth A2DP Codec Negotiation & Persistence** (`payload/bluealsa`, `ui/bt.c`, `ui/settings.c`, `tests/test_bt_codec.py`): Scoped low-latency SBC-only restriction to receiver mode (`HAS_SOURCE=0`), added `--profile=a2dp-source` injection only when neither source nor sink is explicit so sink mode stays clean, added aptX-HD/aptX -> AAC -> SBC fallback, switched sink capability probing to synchronous `bt_capture_wait()`, and preserved `bt_codec` settings across startups.
- **Bluetooth Receiver (Mode 2) Handoff, Readiness & Discovery** (`ui/modelock.c`, `ui/modelock.h`, `ui/bt_avrcp.c`, `src/avrcp/diskos_avrcpd.c`, `ui/ui.c`, `ui/quicksettings.c`): Added `ready` tracking to `bt_rx_state_t` so Mode 2 shows `"Turning on Bluetooth..."` until `bluetoothd --mode=sink`, `bluealsa`, and discoverable/pairable `Adapter1` are live, kept `brcm_patchram_plus`/`hci0` warm on TX -> RX and `!btd_sink` recovery for faster switching, replaced blocking `bluetoothctl` calls with bounded `dbus-send`, debounced transient D-Bus dips, and tightened RX PCM/AVRCP/dialog isolation.

## [1.7-custom] - 2026-11-19

Synchronized with upstream diskOS 1.2.3 (commit `30d36f9`) while preserving 100% of custom fork features: Web UI (`diskos-webd`), full 5-codec Bluetooth suite with paired devices management and live switching, USB DAC Mode 4 host audio, track artwork thumbnails across row-pooled selection lists, 24-hour battery history, single-press hardware sleep/wake, and CJK supplementary glyphs.

### Added (Upstream 1.2.3 Sync)

- **Low-Battery Safe Shutdown & Notices**: Warning notices at <=10% and <=5%, 100% full-charge notice, and 30-second countdown dialog at 0% wired into safe disk contraction and SD sync.
- **Sort Tags & Featured Artists**: Artist, album artist, and album sort tags (ID3 TSOP/TSO2/TSOA, Vorbis comments) order library views without altering display names; "feat.", "ft.", "featuring" credits list guests as their own artists.
- **WAV Metadata Parsing**: Complete ID3 and LIST/INFO chunk parsing for WAV audio files.
- **Complex Text Shaping**: HarfBuzz 14.6.0 and SheenBidi 3.0.0 integration supporting Gurmukhi, Devanagari, Urdu, and Hebrew text with RTL scrolling.
- **Weather Refresh**: Last updated indicator and manual refresh action.
- **Per-Song Embedded Cover Art**: Track artwork resolved per-song rather than per-album.
- **Row-Pool Virtualization**: High-performance row recycling across all library and file lists, seamlessly integrated with track artwork thumbnails.
- **Unified 4 GiB Cover Cache**: SQLite-backed deduplicated cover store with smart pruning.
- **Background Event Delivery & IPC Notifications**: Radio monitor event delivery, non-blocking Wi-Fi supervisor, and scheduled deadline waking (`ui_wake_wait`).

### Fork Custom Features Maintained

- **Bluetooth AVRCP Earbud & Headphone Touch Controls (`diskos-avrcpd`)**:
  - Built standalone lightweight D-Bus MPRIS player daemon (`src/avrcp/diskos_avrcpd.c`, `payload/diskos-avrcpd`) bridging BlueZ 5.54 AVRCP passthrough commands directly to the diskOS playback engine.
  - Resolved stock firmware limitation where uninitialized callback tables in `mq_player` caused BlueZ to reject media controls (`org.bluez.Error.NotSupported`) and drop TWS earbud taps (play/pause toggle, double-tap next, triple-tap previous).
  - Implemented automatic BlueZ process lifecycle recovery (`NameOwnerChanged`) so player registration is preserved across Bluetooth restarts and mode transitions.
  - Integrated real-time bidirectional status synchronization (`Playing` vs `Paused`) via D-Bus `PropertiesChanged` and UNIX domain socket (`/tmp/.diskos-avrcp.sock`), with zero-latency wakeup in `ui_wake_wait`.
- **Bluetooth Codec Auto-Negotiation & Resample Desync Protection**:
  - Fixed sample rate desync where selecting LDAC while connected to AAC/SBC-only TWS earbuds caused high-pitch, sped-up playback upon connection drops.
  - Added automatic codec fallback (`bt_codec_pick`) matching the active sink's supported codecs and syncing `mq_player` sample rate array (`06b3`).
  - Hardened `payload/bluealsa` to restrict codec disabling strictly to receiver mode (`HAS_SOURCE=0`), preserving AAC/LDAC negotiation for Bluetooth headphones.
- **Track Artwork Thumbnails Across Row-Pooled Lists**: 36×36 thumbnails integrated into `rowpool` slots with zero heap allocations during scrolling.
- **5-Codec Bluetooth Suite**: High-resolution LDAC (990/660/330 kbps), aptX-HD, aptX, AAC, and SBC audio sink/source.
- **Bluetooth Receiver Paired Devices Sheet & Codec Dialog**: Filtering for transmitting sources, connection toggles, and live codec switching.
- **USB DAC Host Mode (Mode 4)**: DWC2 USB host power delivery and ALSA playback.
- **Web UI (`diskos-webd`)**: Lighttpd and WebSocket daemon for browser-based remote control.
- **Hardware Single-Press Sleep/Wake**: Fast response via evdev input filter and CST816T touch-to-wake setting.
- **24-Hour Battery Usage Screen**: Charge history logging and discharge telemetry.
- **Safe Vinyl Contraction Shutdown Animation**: Reverse turntable contraction and safe SD unmount before display power-off.

## [1.6-custom] - 2026-11-17

Feature release adding track artwork thumbnails across selection lists, Bluetooth receiver device management with paired devices sheet and live codec switching, unblocked USB DAC host audio playback (Mode 4), modal touch isolation, and circular display layout polish.

### Added

- **Track Artwork Thumbnails Across Song Selection Lists**:
  - Render 36×36 album art thumbnails across Library Songs, Folder Browser, Playlist View, Search, and Up Next lists (`ui/library.c`, `ui/playlistview.c`, `ui/search.c`, `ui/folderbrowser.c`, `ui/upnext.c`).
  - Implemented zero-copy 42px BMP thumbnail lookup (`artcache_thumb_path()`) with 128-entry direct-mapped memory cache in `ui/library.c`.
  - Added user toggle under **Settings > Library > Browsing > Track Artwork** (`song_art`).
- **Bluetooth Receiver Device Management & Live Codec Switching**:
  - Filtered paired devices using BlueZ cached descriptors (UUID `0000110a` A2DP Audio Source vs `0000110b` Audio Sink) to display only transmitting audio sources (phones, tablets, PCs) while omitting headphones/earbuds (`ui/modelock.c`).
  - Added "Paired Devices" modal sheet with connection status, one-tap switching, and device forget actions (`ui/ui.c`, `ui/modelock.c`).
  - Added live receiver codec picker dialog accessible from Now Playing and Mode Lock screens (`ui/bt.c`, `ui/modelock.c`).
  - Integrated receiver controls (Disconnect, Paired Devices, Pair New Device) into Now Playing Options Hub (`SCR_NPHUB`).
  - Added 14 localized strings across 10 languages and updated i18n lookup tables (`ui/i18n/strings.tsv`, `ui/i18n_tables.c`).
- **Developer Tooling**:
  - Added support for deploying and hot-reloading `payload/bluealsa` in `tools/diskos-deploy.sh`.

### Fixed

- **USB DAC Host Audio Playback (Mode 4)**:
  - Replaced premature `!ui_usb_dac_connected()` check in `ui_set_source_mode()` with `fw_has_usb_audio_out()` so DWC2 can switch to host mode and supply VBUS power before enumerating the external DAC (`ui/main.c`).
  - Allowed Mode 4 in `ui_local_playback_allowed()`, MicroSD coldplug mounting, and playlist starts.
  - Fixed `ui_detect_source_mode()` to report Mode 4, preventing spurious "Mode didn't switch" toasts and checkmark reversions.
  - Initialized `usb_dac_disconnected_latched` outside Mode 4 to suppress false disconnect toasts during USB enumeration on initial entry.
- **Bluetooth Stability**:
  - Avoided sending transmitter command `06b3` to `mq_player` in receiver mode, preventing crashes on receiver codec changes (`ui/bt.c`).
  - Added auto-healing watchdog in `bt_rx_worker()` for `bluetoothd` and `bluealsa`.
- **Modal Gesture & Touch Isolation**:
  - Latched `modal_touch` via `screen_modal_open()` in main input loop to swallow edge back-swipes, rim wheel scrolling, and track scrubbing while modal dialogs or sheets are active (`ui/main.c`).
  - Added `LV_OBJ_FLAG_CLICKABLE` to `ui_dialog` panels to eliminate tap bleed-through to scrim layer (`ui/ui_dialog.c`).
- **Circular Display Polish**:
  - Header font step-down to `HEADER_SM` before multi-line split and tightened header vertical descent to prevent screen edge clipping.
  - Inset quick settings header, date box, and battery summary away from round bezel corners.
  - Enforced minimum dialog width and padding in `ui_dialog` to prevent squishing on round screens.
  - Restricted fast-scroll activation to lists with content overflow $\ge 180\text{ px}$.
  - Fixed A–Z rim scroll letter tick index calculation in library view.

## [1.5-custom] - 2026-10-26

Integrated custom release merging upstream diskOS v1.2.2 (`53a9cc5`) into `release/v1.5-custom`, combining all upstream Beam/Cast/AirPlay receiver and device names features with diskOS custom extensions.

### Added & Integrated

- **Upstream v1.2.2 Integration**:
  - **Beam to Cast and AirPlay**: Send music from the Disc's card to Google Cast devices (Nest, Chromecast, smart TVs) and Apple AirPlay speakers and Apple TVs. Includes remote transport control, volume control, track position tracking, and cover art delivery.
  - **AirPlay Receiving**: Use the Disc as an AirPlay speaker with real-time audio playback, cover display, and volume sync.
  - **Device & Bluetooth Names**: Rename the Disc for network display and Bluetooth pairing, with per-device Bluetooth nicknames.
  - **Custom Image Screensavers**: Load custom full-screen artwork from `CustomCover/` on the SD card with interactive preview and selection.
  - **Modernized Audio Restoration**: Reconnect state machine with generation-tracked asynchronous audio restoration (`ui_reapply_audio` / `audio_restore_tick`).
  - **Upstream Settings Hierarchy**: Clean 8-group structure (`Playing music`, `Bedtime`, `Sound`, `Output limits`, `Screen`, `Browsing`, `Maintenance`, `Device`).

- **Harmonized Settings Placement**:
  - **Web Server**: Located under **Network** > **Web Server** (and accessible from Apps tile).
  - **Battery Usage History**: Located under **Battery & Power** > **Usage History** (and accessible from Apps / Quick Settings).
  - **Touch to Wake**: Located under **Display** > **Touch to Wake**.
  - **Shut down**: Located under **Device** > **Shut down** with safety confirmation modal.

- **Preserved diskOS Custom Capabilities**:
  - **Graceful Shutdown Animation & Safe Power-Off**: Reverse boot splash animation on `lv_layer_top` (`ui/splash.c`) with vinyl disc contraction, rainbow track sweeps, and display rail power cut.
  - **Physical Power Button Long-Press Listener**: 3-5s monitor on `/dev/input/event0` (keys 259/265/116) and `aa03` frames with SD-safe quiesce and automated shutdown.
  - **Embedded Web Server & Remote Control SPA**: Background `diskos-webd` daemon with single-page web app for playback control, queue management, volume, and file uploads.
  - **Hardware Sleep & Fast Backlight Resume**: ST77916/CST816T sleep sequencing with sub-100ms instant wake and deep idle (500ms) polling.
  - **Mode Lockdown Screens (`SCR_MODELOCK`)**: Dedicated kiosk-style dashboards for Bluetooth Receiver, USB DAC, and USB Storage modes with quick exit confirmation.
  - **External USB DAC Host Mode (Mode 4)**: USB-C OTG digital audio output with netlink hotplug auto-pause.
  - **Full Bluetooth 5-Codec Suite (Source & Sink)**: Integrated `bluealsa-custom` (BlueALSA v4.0.0, MIT) supporting SBC, AAC, aptX, aptX-HD, and LDAC across both Bluetooth transmitting (headphones) and receiving (smartphones/PCs), dynamically linking against device stock libraries (`libaptx.so`, `libaptxHD.so`, `libldacBT_enc.so.2`).
  - **Bluetooth Low Latency Receiving Mode**: Added setting under **Settings > Bluetooth > Low Latency Mode** (`bt_rx_ll`) enforcing SBC-only sink negotiation to eliminate latency (~80-120ms) for mobile gaming and video playback.
  - **Active Bluetooth Codec Observer**: Real-time D-Bus codec query engine with live badge rendering on Song Info and Mode Lockdown screens.
  - **Display Wake & Sleep Polish**: Synchronized internal player power state via power-key injection on auto-sleep timer expiration, and drained hardware input buffers on power-off transitions to eliminate power-button bounce-back and wake blinking (<50ms instant wake).
  - **24-Hour Battery Usage History**: Real-time ADC fuel gauge dial tracking screen-on time, idle standby, and audio consumption.
  - **Virtualization & Fluid Scrolling**: Retained dynamic virtual list windowing with upstream target-y list position restore.

## [1.4-custom] - 2026-10-20

Major feature release adding graceful shutdown animation, physical button long-press shutdown listener, embedded Wi-Fi Web UI remote control server with single-page browser app, navigation & fast-scroll touch ergonomics, and startup splash enhancements.

### Added

- **Graceful Shutdown Animation & Safe Power-Off**:
  - Reverse boot splash animation on `lv_layer_top` (`ui/splash.c`): contracts the vinyl disc inward from the screen edge over Home (`ok`: 1024 -> 0), warms the hub in the active theme accent, illuminates the Archivo `diskOS` wordmark, sweeps rainbow spectra along the 8 vinyl tracks while flash storage writes drain and synchronize, and dissolves to solid black with display backlight rail cut (`bl_power=4`, `brightness=0`).
  - Hardware power button long-press listener (~3-5 seconds) handling both `/dev/input/event0` (`x2000_key` codes 259/265/116) and stock `aa03` (`POWER_KEY_EVENT_REPORT`) IPC frames with SD-safe quiesce.
  - On-device "Shut down" action under Settings > System > Updates & Maintenance with confirmation modal.
- **Embedded Web UI Server & Remote Control SPA**:
  - Embedded POSIX HTTP/WebSocket daemon (`diskos-webd`) running on port 8080 with token authentication, path jailing (`/tmp/sdcard`), and `/player` IPC communication.
  - Responsive single-page web app (`web/`) with spinning vinyl art, queue management, volume slider, timeline scrubber, MicroSD file explorer, folder creation, and drag-and-drop audio uploads.
  - On-device Web Server management screen (`SCR_WEBUI`) under Apps with live server state indicators (RUNNING, STOPPED, SD READY, NOT INSTALLED), Wi-Fi URL display, and on-device PIN setup.
  - Periodic 500ms atomic background sync of authoritative player state and metadata to `/tmp/diskos_player.json`.
  - Squashfs deployment into `/opt/diskos/` with first-boot extraction hook in `S97diskos_install`.
- **Startup Splash & Player Readiness Enhancements**:
  - Enhanced boot splash light orbit with looping wait phase until `mq_player` is ready (with 12s backstop).
  - Enforced `ipc_player_ready()` checks before transport commands and queue jumps.
  - In-process SQLite `WORK_MODE` reset replacing forked subprocesses.
- **Navigation & Drawer Ergonomics**:
  - Quick Settings drawer back-stack isolation returning cleanly to the caller screen instead of Home.
  - Restored interactive vertical drag gesture for Quick Settings.
  - Scroller getters and auto-scrollbars for all scrollable screens, with touch-theft guards for non-overflowing lists and Library A-Z grid.

### Fixed

- Fixed elapsed time calculation in power shutdown state machine preventing premature "Couldn't shut down - card busy" false alerts during flash sync.
- Closed inherited file descriptors in sync child to prevent hanging on device locks.

## [1.3-custom] - 2026-10-15

Integrated custom release rebased on upstream v1.2.1 (`4cd4a60`). Combines all upstream 1.2.1 enhancements (Ogg Opus decoding, Windows installation toolchain, setup checklists, halo theme enhancements) with hardware sleep stabilization, battery fuel gauge tracking, external USB DAC output, and UI performance optimizations.

### Added

- **Hardware Sleep & Wake Synchronization**:
  - Linux evdev physical power key injection (`KEY_POWER` / code 265) synchronizing `mq_player`'s internal screen-on state with diskOS, ensuring single-press power button wake.
  - Stock CST816T deep sleep sequencing (0mA current draw), 120ms ST77916 timing delay, and panel suspend/resume routines.
  - Settings > Display > "Touch to Wake" toggle (`touch_wake`, default: Off).
  - 200ms standby polling interval to reduce CPU load and battery consumption while asleep.
- **Battery & Power Management**:
  - Real-time battery ADC fuel gauge tracking (`voltage_now` and `capacity`).
  - 24-hour circular Battery & Usage History dial (`SCR_USAGE`) accessible via Apps and Quick Settings.
  - Automated safe shutdown on critical low battery.
  - Instant clock population in Quick Settings drawer (eliminating `--:--` placeholder delay).
- **External USB DAC Host Mode (Mode 4)**:
  - Digital audio routing to external USB DACs via USB-C OTG (V2.40/V2.57).
  - Netlink uevent hotplug tracking (`a60a` 0x0212/0x0213) and procfs monitoring.
  - Transport guard blocking blind playback and preventing queue looping when unplugged.
- **Mode Lockdown Screens (`SCR_MODELOCK`)**:
  - Full-screen interactive dashboards for secondary operating modes:
    - **Bluetooth Receiving**: Displays connection status, active audio codec badge (`LDAC`, `AAC`, `SBC`), phone AVRCP transport controls (play/pause, track skip), and synchronized volume.
    - **USB DAC**: Functions as an external USB DAC slave device for computers/phones with stream format badge (PCM/DSD, sample rate, bit depth).
    - **USB Storage**: Manages SD card mass storage export with unmount safety guidance.
  - Safe edge-swipe navigation: top-edge swipe opens Quick Settings; left-edge swipe opens an exit confirmation prompt returning to Local Playback.
- **UI Performance & Typography**:
  - 14-slot row virtualization in library lists eliminating scrolling stutter on large music cards.
  - Folder-scoped playback and shuffle play in Browse Files.
  - Fast-scroll alphabetical jump popup.
  - Supplementary Japanese Kanji and Kana CJK font tables (3,724 glyphs).

### Fixed

- Fixed screen-off false wake loop and touch freeze on timed auto-sleep.
- Resolved float precision compiler warnings in albumwall and pruned unused header includes.
- Hardened BlueALSA and bluetoothd subprocess management to eliminate IPC lockups.

## [1.2.3] - 2026-11-19

Adds low-battery notices with a safe turn-off at empty, sort tags, featured artists as their own
artists, WAV tags, Gurmukhi, Devanagari, Urdu and Hebrew text shaping, each song's own cover art
and a Weather refresh, makes the Disc's background work, long library lists and screen wakes do
less work, and fixes Now Playing, the side key and Stop while beaming, power-key shutdown,
Bluetooth, Wi-Fi, Custom EQ on V2.57, idle power-off, long file paths, playlists, Last.fm,
resetting settings and installer handling.

1.2.2 users can install the signed app update from Settings > Device > Update diskOS if updates
are allowed. It includes the matching cover helper and delivers the 1.2.3 UI changes without a
full flash. App updates do not replace the boot script or the image's minimum update epoch. The
boot-log correction and newer image minimum come with a full flash using the 1.2.3 installer.
Fresh installs and older versions use the installer.

### Added

- Low battery: notices warn at 10% or below and 5% or below, and announce 100% after charging has
  been observed. On V2.40 and V2.57, a valid 0% reading while not charging shows a "Battery empty"
  dialog and starts a 30-second countdown ("The Disc turns off in 30 s to keep your music card
  safe."). "Turn off now" skips the countdown, then follows the same playback-stop and card-flush
  checks. Detecting charging, a reading above 0%, or unavailable battery evidence cancels the
  countdown. If the checks fail, diskOS keeps card access closed, withholds its power-off request
  and asks you to restart. Other firmware gets notices without diskOS's empty-battery shutdown.
- Sort tags: artist, album artist and album sort values (ID3 TSOP/TSO2/TSOA and ALBUMARTISTSORT,
  Vorbis comments in FLAC/Ogg/Opus, MP4, WMA, APE, and ID3 tags in AAC, AIFF, DSF and WAV) order
  Artists, Albums, A-Z and Album Wall. Display names do not change, and untagged files sort as
  before. Settings > Library > Maintenance shows "Rescan for sort tags" (in place of Rescan
  Library) until they have been read once.
- Featured artists: "feat.", "ft." and "featuring" credits, including "(feat. X)", list the guest
  as their own artist. Album Artist names stay exactly as tagged.
- WAV files read their title, artist, album, genre and track tags (ID3 chunk first, then
  LIST/INFO), with album artist and disc number from ID3. Rescan the library to read them.
- Gurmukhi and Devanagari names are shaped correctly, and Urdu and Hebrew names read right to
  left, with long names scrolling in lists (#20). Latin and CJK text are unchanged.
- Now Playing shows each song's own embedded cover instead of the album's first cover.
- Weather shows when it last updated, with a Refresh button.

### Changed

- Long lists (songs, albums, artists, genres, playlists, Files) reuse a small pool of rows,
  reducing display memory.
- Waking the screen keeps an unchanged cover, with no loading icon and no second decode.
- Album covers share one cache on the card. The new shared cache is capped at 4 GiB and refuses
  growth that would leave less than 1 GiB free. Identical pictures are stored once, older covers
  (except protected ones, such as nearby covers) are removed when space is needed, and old cache
  files are retired during idle maintenance.
- Background album-cover preparation follows the Album Art Cache setting (When Idle, or Idle &
  Charging).
- With the screensaver off, Screen Off happens at the chosen time.
- Finished helper processes no longer wake the CPU every millisecond, and after a restart
  background preparation skips covers already prepared on the card.
- Wi-Fi, Bluetooth and several UI workers use event notifications and scheduled deadlines,
  reducing repeated background checks. Bluetooth restore at startup waits for the player's answer,
  and a Wi-Fi scan asked for during a connection hold runs after it.
- Wi-Fi scanning, connection and radio work run in the background instead of blocking touch
  handling.
- The Vinyl screensaver starts at a new angle each time it opens.
- Beam: one Disc volume press moves the receiver by one step, not two.
- The AirPlay receiving screen stops redrawing while it is hidden or the screen is off.
- Repeated Cast artwork requests reuse one prepared cover.
- The installer and tools are now licensed under GPL-3.0-or-later, the same as the UI. Earlier releases stay under MIT; see NOTICE.md.

### Fixed

- Now Playing: the play/pause icon holds steady while a seek lands; the mode button never starts a
  ring seek (#32); the timer no longer flashes 0:00 after a play mode change.
- Picking a chapter or an Up Next row no longer stacks extra copies of Now Playing; one Back
  returns to where you came from (#32).
- A touch that wakes the screen only wakes it, and cannot press what is underneath (#32).
- Idle power-off: only real volume key presses count as activity (V2.57), so a paused Disc powers
  off on time; a failed power-off is retried.
- Custom EQ on V2.57 edits the ten-band USER presets one band at a time like the stock editor,
  keeping the other bands and their Q values; advanced presets stay protected. Flat no longer
  reports "Couldn't apply EQ". The saved EQ is sent again when the player restarts, and a Gapless
  choice made in the stock UI is used until you choose one in diskOS (#32).
- Wi-Fi: a mistyped password is never saved, starting the UI no longer drops the connection, the
  details screen stays steady while it updates, Forget acts on the network you opened, and a
  connection whose settings could not be saved says so.
- Bluetooth: removing a device that is not playing keeps the current output; turning Bluetooth off
  says so if the output cannot switch back; a reconnect keeps the saved resume position. A
  temporary Bluetooth audio rebuild keeps a manual switch back to Analog.
- Library: a scan never commits after a card swap; a lost scan transaction keeps the library;
  Search and Cover Flow keep up with library reloads, and Cover Flow keeps the selected album;
  card writes are refused when the card is not mounted; navigation gestures wait for open dialogs.
  Library lists such as Albums, Favourites and Playlists no longer show "Library busy" just
  because the player is reading the library at the same time.
- Playlists: export never overwrites a file it did not write; removing a song removes exactly the
  row pressed. Long playlist file names import under distinct names.
- Books: a seek made after a restart is kept; Chapters follow the playing chapter.
- Settings that use the shared save path no longer apply after a failed save, and an unconfirmed
  save says "Saved - not confirmed yet"; the time zone is kept when a reload is refused; manual
  clock saves wait for an earlier save.
- Reset diskOS Settings can restart a partly completed reset; when Bluetooth is off, it explains
  that clearing nicknames waits until Bluetooth is turned on.
- Theme changes wait for radio work to settle and restore the previous choices if they cannot
  complete.
- Last.fm keeps unsent plays on read errors and on account or key errors, and sends no late Now
  Playing after you pause or switch to AirPlay.
- Online Album Art retries a missing cover after Wi-Fi reconnects.
- Installed apps keep longer names and launch paths.
- Closing Lyrics stops an old lookup from starting another request.
- Lyrics skip a leading byte-order mark, and online lyrics are found when the reply has spaces
  around its fields.
- Favourites: a heart that fails to reach the player no longer shows success.
- Plays are recorded while the screen is off.
- Weather keeps the last reading when a new one is invalid, and does not fetch while off.
- The Vinyl screensaver keeps showing the playing song's cover.
- The screensaver keeps unsaved lock-screen edits and does not open over a dialog; an untouched
  colour slider saves nothing.
- A build whose size differs from the pending trial no longer shows that trial's Keep / Go back
  prompt.
- AirPlay: leaves its queue cleanly. Cast: rejects oversized positions, and the picker keeps found
  devices.
- Cast: a receiver Stop shows stopped on the Disc. Disc Play reloads the same song from its last
  usable reported position, which can be earlier than the actual stop.
- On V2.57, the Disc's play/pause key pauses and resumes the Cast or AirPlay receiver while
  beaming, without starting local playback. Other firmware keeps its previous key behavior.
- Power key: when the player announces shutdown, diskOS stops new card work, stops cover helpers
  and image previews, and attempts to drain and flush pending work before the player turns off. An
  existing shutdown is joined. If the player restarts, card access resumes and the library is
  checked again.
- A shutdown failure while the screen is off shows its restart notice when the screen wakes.
- Long file paths: diskOS carries complete absolute track paths of up to 1023 bytes through the
  library, playback display, lyrics, Song Info, playlists, artwork and Beam, including audiobook
  resume and play history. Oversized paths are refused or skipped instead of cut short; an
  oversized current-track report shows Track unavailable / Path too long.
- Dialogs and menus own the whole touch that starts on them: with one open, a press no longer
  seeks Now Playing, scrolls the rim, drags Cover Flow or swipes the screen behind it, and a
  dialog that opens during a gesture cancels what the gesture started. The volume overlay allows
  seeking and scrolling with touches that start outside it.
- Artists: a stray control character between commas in an artist tag no longer shows up as its own
  blank artist.
- Installer: the flash check now rejects a page the Disc's memory reports as unreadable instead of
  accepting it.
- Installer (Linux): if the bundled squashfs tools fail their check (seen on Fedora 44), the
  installer checks a complete pair of system tools the same way and uses them (#33). The bundled
  tools are now built with musl and no longer crash there.
- Installer: during an update the boot log no longer says the stock UI will run; it says the old
  UI is being replaced and reports the outcome on its own line.
- Wi-Fi, Beam, EQ and power messages (low and full battery, the empty-battery dialog and shutdown
  messages), the sort-tag rescan label and "Couldn't apply the theme now" are translated, and the
  Vol Keys hint is translated in Italian and Russian.
- Small fixes: the receiver name under the volume arc wraps inside the arc, Source picker titles
  stop before the selection mark, the AirPlay receiving screen has no card edge ring, and Add to
  Playlist messages are never hidden by the picker.

## [1.2.2] - 2026-10-24

Adds Beam (play the Disc's music on Cast and AirPlay speakers and TVs), AirPlay receiving from an
iPhone or Mac, a custom screensaver image, editable device and Bluetooth names, optional update
checks, a swipe up to Home, a closing animation when the Disc powers itself off and a Get
firmware button in the installer, and fixes startup, Bluetooth, library, charging, Hebrew
text, Up Next and installer handling.

1.2.1 users can install the signed app update from Settings > System > Update diskOS
if updates are allowed. Fresh installs and older versions use the installer.
App updates do not replace the boot install script or the system image. Changes marked
"Requires a full flash" need the complete 1.2.2 installer.

### Added

- Beam: play what is on the Disc on speakers and TVs on your Wi-Fi. Open it from the Beam button
  on Now Playing, the first row of the Options page, or the Beam tile, which is off until you
  add it under Settings > Controls > Quick Settings. The picker lists Cast and AirPlay devices
  found on your network, each marked with its type. While you beam, the playback controls and
  the volume dial control the receiver, and the Disc stays quiet. Beam needs press, double press
  and long press volume-key actions set to Adjust Volume; switching them to track controls is
  unavailable while beaming.
- Beam to AirPlay: PIN pairing uses a keypad on the Disc and remembers successful
  pairings. If pairing fails before PIN entry, Beam keeps the failure on screen so you
  can retry. AirPlay 1 receivers (marked "AirPlay 1") are listed too; ones protected by a
  password are not supported. AirPlay beaming decodes mono or stereo MP3, FLAC and PCM WAV at
  8-384 kHz. The Disc converts AAC, ALAC, Opus, Ogg Vorbis, WMA, APE and DSD for the receiver as
  it plays. AirPlay output is 44.1 or 48 kHz at 16 or 24 bits, depending on receiver support;
  AirPlay 1 uses 44.1 kHz at 16 bits. The Beam screen shows the output rate and bit depth and
  offers a Volume button.
- Compatible AirPlay receivers show the track's cover, title, artist and progress.
  TV remotes can play, pause and skip to the next or previous track where supported.
- Beam to Cast supports MP3, AAC, Opus, Ogg Vorbis, and 16- or 24-bit FLAC and PCM WAV up to 96
  kHz, in mono or stereo. Google Home Mini receivers accept FLAC up to 48 kHz. ALAC, AIFF, WMA,
  APE, DSD, WavPack, SACD ISO files, CUE tracks and audiobooks cannot be beamed and say so.
- Beam follows library selections, favourites, playlists, play modes and Up Next. For AirPlay,
  hold an upcoming track to play it next or remove it. Unsupported tracks show a reason, and
  automatic queue progression reports skipped tracks.
- Beam offers Search again, Wi-Fi settings, Cancel while connecting and Stop beaming.
  When the current track can continue on the Disc, Stop beaming and Play on Disc
  resume its last playback position once the receiver is known to have stopped,
  without briefly playing from 0:00 or flashing 0:00 on the clock.
  If Cast has no track to resume, Stop beaming ends the session and leaves the
  Disc paused. AirPlay offers Forget pairing after a PIN
  or verification failure. Its Play on Disc confirmation explains when only the current
  track can continue or the receiver may still be playing.
- While beaming, lyrics follow the remote track, Favourite toggles for the playing track are unavailable, and Song
  Info hides the Disc's output sample rate. Cast listening can scrobble to Last.fm; AirPlay
  sending and receiving do not. Remote sessions hold off idle shutdown, and the sleep timer ends
  remote playback.
- AirPlay Receiving: pick it as a source (Quick Settings > Source, or Settings > Network > Audio
  Source) on V2.40 and V2.57, then choose the Disc on your iPhone or Mac. It appears as SNOWSKY
  DISC. Now Playing shows the sender's track, artist and cover. The Disc does not power off from
  idle while the receiving screen is up. Return to Local takes you back to local playback. The
  row is hidden on V2.09 and V2.28.
- AirPlay Receiving has a themed Now Playing view with playback controls, timing when supplied,
  connection retry and Wi-Fi settings. Return to Local asks for confirmation when needed;
  Options offers Return to Local and Source. A sleep timer ends receiving, and idle shutdown
  stays blocked even if receiving has failed or its state is uncertain.
- Custom screensaver image: Settings > Display > Saver Style > Custom shows your own JPG, PNG,
  BMP or animated GIF from the CustomCover folder on the SD card. GIFs must be 4 MiB or smaller
  and no larger than 364 x 364. Choose Image opens a preview screen (some images show a placeholder), and the saver can overlay
  Time, Date, Battery, Now Playing and Weather, in a font of your choice (Theme, Plain, Digital,
  Mono or Rounded) at the top, centre or bottom. If the image cannot be used, the saver falls
  back to Minimal.
- Custom starts with Time and Date on, the Theme font and Bottom position. Use Saved Image
  reuses the last image; Preview shows the complete result with labelled sample data where
  needed. Tap Save to keep overlay, font and position changes; leaving Custom without saving
  discards them. Weather uses the last reading, marks older readings Cached and hides them after
  two hours; Custom and Preview start no weather requests.
- Editable names: Settings > Network > Device name sets the Disc's network name (letters, digits
  and hyphens, up to 32 characters, starting and ending with a letter or digit) and the name
  Beam shows to receivers. It applies after a restart. Requires a full flash. Settings > Network
  > Bluetooth name sets the name other Bluetooth devices see (printable ASCII, up to 32
  characters and nine words). A paired device's details have Rename to give it a nickname on the
  Disc; Use original name restores it. Reset diskOS Settings clears both names and all
  nicknames, and keeps your pairings.
- Settings > Device > Automatic Update Checks (off by default). When on, the Disc looks for a
  new diskOS release now and then over Wi-Fi and shows a one-time "diskOS x.y.z is available"
  notice and a dot on the Update diskOS row. It never downloads or installs without your tap.
- Update downloads show a progress bar with a percentage and a Cancel button, and then the
  Verifying and Saving steps.
- Swipe up from the bottom edge of the screen to go Home. A swipe right from the left edge still
  goes back one page. Going Home closes the screens above it; Library next opens at its top
  level.
- Closing animation: when the sleep timer shuts the Disc down, or it powers off after being
  idle, with the screen on, the screen closes into the disc, a light travels once round the ring
  while the card is saved safely, and the screen fades to black when it is done. If the save
  cannot finish, the screen comes back. Turning the Disc off with its power key is unchanged.
- Installer: Get firmware downloads the official FiiO firmware for the version on your Disc,
  checks it against the installer's recorded checksum and keeps it on the computer for next
  time. You can still choose a firmware file you downloaded yourself. If the download fails, the
  installer offers FiiO's download page and checks your Downloads folder.

### Changed

- Added SIL OFL 1.1 licence notices for the Beam glyph and merged icon font data, and Chromium
  copyright notices for the Cast schema files.
- Settings is organised into eight pages: Playback, Audio, Network, Display, Library, Controls,
  Battery & Power and Device, with short section headings inside the longer pages. Choose a
  Settings page to reach its rows. Some rows open a picker or further controls. Battery & Power
  shows the battery's charge, health, cycles and temperature. Device Info now includes what
  About showed. Working Mode is now called Audio Source, Old tags is Tag Encoding and Update
  from SD Card is Stock Update Guide. The DSD Output placeholder is gone. The Quick Settings
  picker shows how many tiles are selected: up to six, or five when playback controls are shown.
- Settings switches sit on their rows. Gain, DRE and Gapless are now on/off switches instead of
  cycling rows, the Wi-Fi and Bluetooth rows in Settings > Network carry their own power switch,
  and Equalizer and Saver Style open a list of choices.
- Settings remembers each page's scroll position; choice lists open with the current selection
  in view, and setting shortcuts reveal the relevant row. Outdoor Mode changes return to its
  setting. Tapping an off Wi-Fi or Bluetooth row starts the radio; further taps wait until
  startup finishes.
- Settings rows no longer carry a line of help text under them, except for a few one-line hints
  such as Gain ("For demanding headphones") and ReplayGain ("Evens out track volume").
- Page titles are centred and use up to two lines. A title that still does not fit, such as a
  very long album name, ends with "...".
- Search has a wider field below its page title, and Custom EQ leaves room for longer titles.
- Shared information and confirmation dialogs now fit their text. Longer messages scroll above
  buttons that stay in view.
- Audiobook chapters and narrator details are read in the background. The chapter list shows
  "Loading chapters..." until they are ready.
- Bluetooth details load in the background with Checking and Unknown states, and offer Connect
  or Disconnect, Rename, Use for audio and Forget This Device. Connection failures identify the
  step that failed.
- Full-screen album art shows the current track's sharp 360 px cover in every theme, instead of
  the player's cached online-art file or a blurred backdrop. It is drawn edge to edge, and the
  border lines some themes drew around it are gone.
- Something keeps its clock colon steady on Home and the screensaver instead of blinking.
- The Quick Settings handle is at the bottom of the panel, where the swipe up that closes it
  starts.
- Reinstalling with the full installer starts the diskOS version inside that installer and
  clears downloaded diskOS updates. Settings and music are kept. Requires a full flash.
- Bluetooth headphones: on V2.57 diskOS no longer switches the Bluetooth codec a few seconds
  after the headphones connect. The stock player applies the codec chosen in Settings > Network
  > Bluetooth Codec, and changing that row sends the choice at once.

### Fixed

- Cast and AirPlay covers update when the track changes, including covers that become
  ready after playback starts. Beam waits up to 15 seconds for a missing cover.
- Beam to Cast: seeking, volume keys and the volume dial now control the receiver;
  elapsed time follows receiver reports, and returning to the Disc resumes that position.
- Beam keeps connection and pairing failures on screen with retry guidance, and opens
  Controls directly when volume-key settings need changing. The search ring moves only
  during discovery.
- Battery & Power keeps each battery reading on its own line, including temperature.

- macOS installation bundles Python, modern Tk, libusb and LZO tools, unblocks bundled tools and prevents sleep during flashing; Safari ZIP guidance is clearer.
- Wi-Fi keeps your saved on/off setting across startup and retries reconnecting automatically while showing when Wi-Fi is starting.
- Beam: searching for speakers and TVs no longer fails before the network search starts.
- Slow left-edge Back swipes work where another control does not own the gesture. Selecting a
  track in Up Next returns directly to the existing Now Playing screen.
- The Analog screensaver shows the correct hands immediately on entry.
- Playlist creation, additions, removals and imports, and favourite removals report failures.
  Failed playlist creation keeps the entered name ready to retry.
- Audiobooks report unavailable chapters and failed position saves.
- A failed Custom EQ read keeps the previous curve and slot, and refuses editing until a
  successful read.
- Last.fm retries account and session setting saves that could not finish.

- "Player didn't respond" no longer appears at startup. Automatic commands at boot wait until
  the player has answered, and a real failure is reported at most once per boot (issue #29).
- Computer audio: the USB DAC source (the Disc as a computer's sound card) sends the work mode
  that plays the computer's audio (issue #24).
- Library: one unreadable or hidden entry on the SD card no longer stops deleted songs and books
  from leaving the library. Only the affected folder keeps its rows (issue #27).
- Library: a tag read that could not finish no longer replaces a song's stored tags, and large
  Ogg, Opus and Vorbis comment blocks are read without loading embedded pictures. A busy library
  no longer shows as empty.
- Cover Flow drops albums deleted from the card after a rescan, and retries a failed reload.
- Hebrew titles, artists and albums no longer show boxes in Library and Now Playing. Letters are
  shown, but right-to-left ordering is not corrected (issue #20).
- Vinyl Now Playing draws a round record in every theme with a smaller centre label, and the
  centre label no longer overlaps the no-cover note.
- The Quick Settings Wi-Fi tile shows whether Wi-Fi is actually on, not only the saved choice.
- The charging icon follows the stock player's own charging report: it shows while the Disc
  charges and goes away when the battery is full. The Disc does not power off from idle while it
  is charging.
- The Disc does not power off from idle while Bluetooth Receiving is selected, while it is a computer's sound card (USB DAC), or while its
  card is open on a computer (USB Storage).
- Library: Back, and coming back from another screen, return you to where you were in the list,
  with the item you opened in view, instead of the top.
- Up Next and the Beam queue no longer show 1440:00 for a track whose length is not known yet; a
  real recording of 24 hours or more keeps its length.
- If a Bluetooth speaker or headphones disappear while playback is paused, the Disc returns its
  output to itself quietly instead of leaving the player routed to the missing device.
- Text entry over its length limit shows "Text too long" instead of being cut short.
- Windows: flashing no longer fails when the temporary folder is a short (8.3) path, for example
  with a user name that contains a space. A flash that cannot start because Windows validation
  refuses it reports E304 with no recovery wait (issue #26).
- macOS: rebuilding the native tools from source checks the linked Homebrew packages and their
  bundled libraries, and accepts a revision suffix or several installed versions (issue #23).
- A full flash gives each installer image its own identity, so flashing an older installer can
  no longer leave a newer saved app update selected. Requires a full flash.
- A saved app update is kept and checked again on the next boot when the boot script could not
  finish verifying it, instead of being deleted. Requires a full flash.

## [1.2.1] - 2026-10-14

Adds Ogg Opus support and Windows installation, updates the installer experience and
startup animation, and fixes text, playback, Wi-Fi, screen wake and app-update handling.

1.2.0 users can install the signed app update from Settings > System > Update diskOS
if updates are allowed. Fresh installs and older versions use the installer.
App updates do not replace the boot install script. Fixes marked "Requires a full
flash" need the complete 1.2.1 installer.

### Added

- [Public website](https://b0hemia.github.io/diskOS/) with screenshots, a feature tour
  and installation links.
- Ogg Opus support for .opus, .oga and .ogg files: the scanner reads their tags and
  available lengths, and playback uses the Disc's stock player. When the player's
  title is empty or matches the filename, diskOS reads the file's TITLE tag and
  uses it when the read succeeds. If tags are absent or unreadable, the player's
  title is retained. Lengths the scanner cannot read remain unknown.
  The resolved title also reaches the current Up Next row, Song Info, lyrics and
  online artwork searches, and Last.fm.
- Playback progress around Home's now-playing border in the halo theme.
- Settings > System > Old tags: Auto / Western / Cyrillic for legacy music tags and
  CUE-sheet text. Auto is the default and guesses CP1251 Cyrillic; Western keeps
  Latin-1 decoding, and Cyrillic selects CP1251. Use Rescan Library after changing
  it. Valid UTF-8 and UTF-16 tags are unchanged.
- Windows 10/11 x64 installer support. Extract the complete
  `diskos-installer-windows-x86_64.zip` and open `diskos-installer.exe`.
  Keep `_internal`, `RECOVERY.txt` and the other files together. The program is
  unsigned; Windows SmartScreen may warn on first run.
- A Ready checklist before image preparation, with flash-mode detection, USB driver
  or permission hints, the firmware choice and installer tools. It shows items
  needing attention and a Refresh action. When no Disc is found, it explains how
  to power off, hold Volume Down and connect USB; the screen stays black.
  Checklist warnings do not block the install. Firmware and actual USB access
  are checked before flashing.
- A confirmation screen listing the firmware base, duration and update choice.
  Begin flash stays disabled until the acknowledgement is ticked.

### Changed

- The Default theme is now called halo.
- The installer on Windows, macOS and Linux uses the website's diskOS wordmark,
  Archivo and Michroma display lettering, a disc illustration, quieter sections
  and a rose primary button. Dynamic text uses the system font; no fonts are
  installed on the computer. Dev is under Advanced.
- The installer has dedicated preparation, flashing and result views. Flashing
  shows elapsed time, progress and a reminder to keep the Disc connected and
  computer awake. Details opens the log. Success explains the next step; errors
  show the code and recovery action. An unknown flash result shows the 25-minute
  wait and offers no Back action.
- The installer layout is compact for 1366x768 screens. Taller content scrolls
  inside the window, and result-screen Back and Close buttons remain outside
  the scrolling content.
- Restore stock firmware uses the saved stock image and offers a firmware ZIP
  picker only when no saved image is found. For a damaged saved backup, use
  `restore-stock --firmware <zip>` to rebuild it from matching stock firmware.
- Remove installer data clearly describes host cleanup. It removes saved state
  and owned GUI logs, while keeping the app and Windows USB driver binding.
  It does not remove diskOS from the Disc.
- A new startup animation: a light splits into two spectra across the disc,
  the diskOS wordmark appears in the hub, and the hub opens to reveal the
  interface. It lasts about 2.4 seconds; the glow follows the theme's accent.
  The wordmark uses Archivo, matching the website and installer.
- Settings > Display > Disc Colour is removed. It controlled only the previous
  startup drawing; the new animation uses the theme's accent.
- Theme details extend through lists, empty states, missing artwork and
  screensaver song displays: hi-fi's amber row lights, bauhaus's geometric
  bullets, blueprint's figure numbers and drafting marks, stone's pebble
  controls, and zine's tape and pressed-row underlines.
- Something has a blinking clock colon, dot arrows and a dotted Now Playing
  progress ring. Terminal has a blinking header cursor, aligned playlist
  durations and a highlighted Now Playing label in Up Next. Hi-fi uses bezel
  ticks for progress; stone uses a fading progress arc.
- Bauhaus Now Playing fills the left half with artwork, uses sharper covers
  when available and gives queue position its own line.
- Screensavers show song text while playing and hide it when paused. The Analog
  dial is smaller and higher. Vinyl hides song labels while showing a cover
  and keeps fallback text when no cover is available.
- Unchanged song and clock text no longer causes repeated text and layout work.
  Now Playing title scrolling stops off screen, and Vinyl rotation stops when
  there is no cover. With Covers only selected, idle cover preparation waits
  for work instead of waking every second.
- Screen-off drawing is paused and repainted before the backlight returns.
  Cover Flow and the Library scroll-letter timer stop checking when idle.
  Library row loading pauses on other screens and resumes on return.
  Sliding screens avoid repainting areas already covered by the moving panel.
- A-Z jumps wait for their target rows without building the remaining list
  at once; manual scrolling cancels a pending jump. Large playlists build
  rows incrementally. Folders are read in the background.
- Cover Flow prepares missing covers in the background, uses placeholders
  until they are ready and releases its cover memory after leaving.
  Library buffers are allocated as needed rather than all at startup.
  Album track-order reads are batched when possible, and artist queue
  membership checks use less work.
- Rescans skip embedded artwork when reading tags and look up existing files
  more efficiently. Cancelling or failing a rescan no longer forces an
  otherwise healthy library to reload.
- Unchanged settings and playlist records avoid unnecessary writes. Playlist
  counts are read together, and Last.fm avoids repeatedly rereading its queue
  just to count pending scrobbles.
- Wi-Fi checks back off while a connection remains down and return to faster
  checks after activity, wake, network recovery or a Wi-Fi setting change.
  Weather skips background downloads while offline, fetches after reconnecting
  and backs off repeated connected failures.
- Weather requests now use HTTPS.

### Fixed

- Keep or Go back is not asked again after changing theme, appearance, text size
  or language. A failed save leaves the question open for retry.
- Later app updates can complete their trial after an earlier update was kept,
  instead of rolling back because the running-build record outgrew its buffer.
- After confirmed playback, failed update-health saves are retried for a few
  minutes rather than abandoned after one attempt.
- A build previously rolled back on this Disc is refused before its bundle
  downloads, with an explanation.
- The boot install script no longer performs installation during shutdown.
  Requires a full flash.
- The 1.2.1 system image refuses saved app updates below its update limit.
  An app update does not change that image limit. Requires a full flash.
- Keeping an update waits until the previous saved version has actually been
  moved aside. If that move fails, the update remains on trial instead of
  being moved inside the previous version's directory. Requires a full flash.
- If a trial start cannot be recorded, that boot uses the previous accepted
  or flashed app and leaves the trial for a later start. Requires a full flash.
- A proven healthy update remains on trial if saving its approval fails,
  with promotion retried on a later start. Requires a full flash.
- On startup, an install log larger than 64 KB is trimmed to its newest
  300 lines. Requires a full flash.
- The boot installer removes its spare rejected-app copy after verifying
  the installed app, freeing space for updates. Requires a full flash.
- Returning from Now Playing to top-level Songs, Albums, Artists or Genres
  no longer rebuilds the list.
- Installer console output uses readable replacements for characters the
  terminal cannot display.
- Missing or unloadable firmware-decryption dependencies stop the installer
  before firmware work with E105 and corrective instructions.
- Unknown flash results explain the required wait: leave the Disc powered
  and connected, and the computer awake, for at least 25 minutes after the
  error. Do not retry or disconnect during that wait.
- USB flashing handles partial transfers and bounds stalled communication.
  Reconnection requires exactly one device at the same USB location.
- Chinese, Japanese and Korean names and titles use the stock font fallback
  across themes and text sizes. Latin-1 accented letters retain the zine and
  something title faces; zine also retains its face for Cyrillic U+0400-U+045F.
  Theme letter case handles Latin-1, Latin Extended-A and those Cyrillic pairs.
- V2.57 Wi-Fi skips the extra startup hold when Bluetooth is saved off.
  Other startup cases can still take about a minute.
- Headphone output can recover after a UI restart or boot that left the
  player routed to Bluetooth without a connected audio device (issue #9).
- On V2.57, one power-button press wakes diskOS Screen Off. Button wake
  restores the user's diskOS brightness.
- Now Playing accepts song details containing double quotes rather than
  retaining the previous song.
- diskOS briefly checks for a missed track advance near a track's end while
  the screen is lit, and checks once on wake. Advancing from one mono Opus file
  to another can still leave the old track displayed. Some mono FLAC, MP3 and Opus
  files still play slowed down in the stock player.
- Returning to Now Playing retries missing artwork after a theme restart or
  a temporary refusal of card access.
- Missing and blank artist tags appear under Unknown artist, and opening
  or playing that group finds its songs.
- Screensaver titles and artists refresh for tracks sharing a path, including
  CUE and SACD ISO tracks. Song displays leave room below the date and stay
  inside the round screen at different text sizes.
- Weather unavailable remains tappable on Home. Cancelling the city keyboard
  preserves the saved city; saving an empty city selects automatic location.
- Zine search text, placeholder and cursor remain readable. A populated
  search field stays clear of Back's touch area and the round screen's edge.
- The A-Z grid is readable in zine's dark appearance and dims the list behind
  it in every theme. Long translated Scan Library labels fit the round screen.
- V2.57 Custom EQ sliders visibly show their view-only state; tapping a band
  explains "Not on this firmware".
- Switching Wi-Fi networks renews the address for the selected network.
  Network details refresh during connection; IP and router values wait for
  a ready connection. Slow connections get about 75 seconds before failure,
  and status and scan checks have time limits.
- Saved Back swipe distances are clamped to 20-200 pixels when loaded.
- Delayed song details alone no longer trigger "Couldn't start playback".
  The playback-start check uses player progress and audio-output evidence;
  ambiguous brief starts retire quietly instead of producing a late error.

## [1.2.2] - 2026-10-08

Adds playback queue with history, 24-hour battery and usage history screen, instant quick settings clock, folder shuffle and A-Z jump controls, virtualized library list performance, extended Japanese CJK font coverage, and Bluetooth/IPC synchronization hardening.

### Added

- **Playback Queue with History and Folder Scope**: Dedicated Up Next queue viewer showing upcoming tracks, playback history, and folder-scoped queues, filtering dummy 24-hour durations.
- **24-hour Battery & Usage History Screen** (`SCR_USAGE`): Interactive 24-hour circular dial showing battery charge level, charging status, screen-on time, and playback time; accessible via new Battery tile in Apps or Quick Settings status shortcut.
- **Quick Settings Live Clock & Battery Shortcut**: Instant system clock and date display upon opening (eliminating the `--:--` placeholder delay) with a clickable battery shortcut directly to the usage dial.
- **A-Z Jump Index and Folder Shuffle Play**: Fast-scroll alphabet jump index grid in Folder Browser and Album Wall, plus Folder Shuffle Play action.
- **Supplementary CJK Japanese Kanji / Kana Font Coverage**: Expanded supplementary font tables with 3,724 Japanese glyphs for complete metadata rendering.
- **Custom OTA Update Tooling**: ECDSA P-256 key generation (`diskos-ota-keygen.sh`) and Wi-Fi binary signing/push staging (`diskos-ota-push.sh`).

### Changed

- **Music Library Virtualization**: Recycled row slot pool (`virt_update`, `virt_populate_row`, `virt_init_pool`) eliminating scrolling stutter on collections with thousands of tracks.
- **Deployment Tooling Improvements**: Added stream progress display (`pv`), remote MD5 pre-swap verification, structured 5-step UI swap, and SSH warning suppression in `diskos-deploy.sh`, `diskos-shot.sh`, and `diskos-touch.sh`.

### Fixed

- **Bluetooth & IPC Playback Title Mismatch**: Resolved rapid-skip metadata mismatch (e.g. "Shiawase Negau Kanata Kara") via `ipc_set_quiet` / `ipc_player_ready` synchronization; hardened Bluetooth subprocess lifecycle (`sync_system`, `bg_system`).
- **Now Playing Navigation Back-Stack Cycle**: Fixed back gesture cycle loop between Now Playing and Queue, added `ui_np_seek_cancel()` to cancel seek gestures when navigating away.
- **Album Wall Scrub Bubble**: Constrained A-Z scrub bubble popup to active scrollbar dragging, avoiding unwanted popup during normal album art swipe gestures.

## [1.2.1] - 2026-10-06

Adds Mode Lockdown screens, external USB DAC host mode audio output, and hardware sleep & backlight power-sequencing fixes.

### Added

- **Mode Lockdown screens**: Dedicated full-screen lockdown interfaces for Bluetooth Receiver, USB DAC, and USB Storage modes with theme kit styling, circular layout fitting, live connection badges (sample rate/bit depth), Bluetooth AVRCP controls, and swipe-to-exit prompts.
- **External USB DAC host mode output** (`USB Audio`): Route local playback directly to an external USB DAC over USB host mode, with automatic disconnect detection (pausing and null-routing) and clean resumption on reconnect.
- **Touch to Wake toggle** under **Settings -> Display** (default: **Off** for maximum standby battery life). When disabled, the touch controller enters hardware deep sleep (0mA) matching stock standby; when enabled, tapping a dark screen wakes the device.
- Authentic procedural vinyl record placeholder on the screensaver when playing tracks without album art, preventing a pitch-black screen.

### Changed

- Screen sleep now executes the exact stock hardware power-sequencing: CST816T deep sleep (`0x2000ef03`), backlight rail cut (`bl_power = 4`), 120ms controller discharge delay, and ST77916 LCD panel sleep (`0x2000ef01`).
- Screen wake executes stock resume sequence: ST77916 exit sleep (`0x2000ef02`), 50ms stabilization delay, backlight restoration, and CST816T resume (`0x2000ef04`).
- Screen off timeout now operates independently when the screensaver is set to Off.
- Reduced dark-screen main-loop polling interval to 200ms to cut CPU wakeups in half during standby.
- Aligned `source_send` IPC sequence with stock firmware for USB DAC (`0666000C0006` -> 100ms delay -> `0642000C0002` -> `0657000C0001`) and Bluetooth Receiver modes.

### Fixed

- Single-press physical power button wake: synchronized `mq_player`'s internal `screen_on` state via Linux evdev KEY_POWER injection on auto-sleep and touch-wake, ensuring single-press wake without touching process memory.
- Prevented blind touches on a dark screen from clicking or pausing UI controls underneath by disabling LVGL's touch input device while the screen is off and draining finger release on wake.
- Fixed auto-sleep triggering a false manual power-button blank event in the backlight poll loop.

## [1.2.0] - 2026-10-02

Adds V2.57 firmware support, more library and display choices, and signed in-app diskOS updates.
Installing 1.2.0 requires the complete installer and a new flash.

### Added

- Install from unmodified official V2.57 firmware, alongside V2.09, V2.28, and V2.40. The
  installer checks the Disc's existing kernel and recovery against the image before writing.
- Seven themes alongside Default, dark and light appearance, Outdoor Mode, font sizes, and an
  interface language choice with English fallback for missing text.
- Up Next shows the current queue and lets you jump to an upcoming song. Artists and Genres can
  open albums or All Songs.
- Library indexing for AAC, OGG, APE, AIFF, WMA, DSF, DFF, DTS, external CUE sheets, and SACD ISO
  track rows. Indexing does not guarantee playback of every format.
- Song Info with available audio and file details; settings for Album Artist grouping, Play
  Through Folders, track numbers, online album art, and online lyrics. Local and embedded lyrics
  remain available when online lyrics are off; timed lyrics can follow playback.
- Song lengths in library song lists and Up Next, read from the file when the library is scanned.
  Songs whose length can't be read show no length.
- Manual date and time, time-zone choice, and Automatic Time. A new startup animation has a
  selectable Disc body colour.
- On V2.57, screen rotation, volume-key actions, idle power-off, a charging limit, and a choice
  to pause or request shutdown when the Sleep Timer ends.
- Bluetooth Codec selection on V2.57. On other firmware the row says "Not on this firmware".
- Device Info, battery/board temperature, and a reset for diskOS appearance and behavior
  settings that keeps music, network, Last.fm, EQ, and audio settings.
- Signed in-app diskOS updates for later releases. The 1.2.0 release image includes the diskOS
  release key by default; its GUI checkbox, "Allow diskOS updates over Wi-Fi", starts checked.
  Untick it or use `--no-ota` to omit the key; `--ota-key PATH` uses your own public key.
  Settings > System > Update diskOS updates only the diskOS app, not stock firmware or the whole
  image. Allow diskOS Updates can stop downloads; turning it off with a staged update offers
  Discard or Cancel. A trial update offers Keep or Go back and rolls back if it fails to start.
  The first update over Wi-Fi will be a release after 1.2.0.
- A macOS release package for Apple Silicon with prebuilt flash tools.

### Changed

- Album artwork is now decoded by a new helper, `diskos-artdec`, instead of the stock `ffmpeg`
  command (which stock V2.57 ships without image decoders). It runs as a separate short-lived
  process and covers embedded and same-folder artwork on every supported firmware. Cached covers
  are rebuilt once after the update.
- Restart is back in Settings. It waits for diskOS card work and a successful flush; if either
  cannot finish, it reports the problem and leaves the Disc running.
- Library rescans show progress and a Stop action. Cancelling keeps the previous library.
- Playlists retain their order and appear in the stock playlist registry. You can add a displayed
  album, artist, or genre song list, remove a song, and rename, export, or delete a playlist. M3U
  import searches card folders within limits and preserves a differing same-name playlist.
- V2.57 Favourites use the player's favourite queue and row identity. Gain is available on V2.57;
  its Custom EQ editor is view-only.
- Update from SD Card identifies a file named like a stock update and explains the stock route;
  diskOS does not run that update.
- Wi-Fi lists place the connected network first and handle encoded names, passwords, and
  connection feedback more carefully.
- Setup and tool builds now work on Arch, CachyOS, and Fedora as well as Debian and Ubuntu;
  `doctor` identifies the Linux distribution.

### Fixed

- The installer reports a USB-permission problem when it sees a mask-ROM Disc but cannot open it.
- Saving the clock no longer waits on the interface loop for the RTC.
- Album cover caching no longer depends on an inode that can change for the same card file.
  Saved accent colours can refresh when cover content changes.
- Playlist export uses a unique temporary file instead of a fixed name that could overwrite a
  user's file.
- A refused playback send no longer opens Now Playing as if playback started. Delayed local-player
  setup no longer interrupts a song that has already begun. CUE and SACD track replay avoids a
  timeout route reset that could stop a live stream.
- A back swipe starting on a control no longer also taps that control, which could go back two
  screens or change a setting.
- Long one-button messages are no longer covered by the OK button.
- With Weather on Home off, diskOS no longer makes a weather request at startup.

## [1.1.3] - 2026-09-24

A safety release. The stock FiiO player, which diskOS runs alongside, tries to unmount the microSD
card and then deletes everything at the card's mount point, without checking that the unmount
worked. If the card is still mounted, this can delete its contents. The flaw is confirmed in the
stock player on V2.09, V2.28, and V2.40. It has not been proven to be the cause of the two reported
card wipes. Every diskOS user should update; updating requires the complete installer and a new flash.

### Added

- A delete guard in the flashed image, at `/bin/rm` and first on the stock player's `PATH` (so the
  stock fallback and watchdog launches are covered too). It refuses `rm` on the card or anything on
  it; the card's folder can only be removed when it is empty and unmounted. It blocks this specific
  deletion path, not every possible way to lose data.
- A boot selector that runs before diskOS starts and decides once per boot between diskOS and stock.
  Any missing or invalid result boots stock.
- Hold Volume Up for about three seconds to force-close an external app. A message says if this is
  unavailable.
- Extra punctuation in the 14, 16, 18, and 20 px interface fonts, and eight more CJK characters in
  the fallback font. This is not full CJK support.

### Changed

- USB Storage now waits for diskOS to finish reading and writing the card, confirms the card really
  was handed over and really came back, and only then resumes artwork caching. A pending handoff
  survives a UI restart.
- USB Storage is refused during a library scan, and whenever diskOS cannot confirm that the card is
  protected or who owns it. If a handoff is left uncertain, diskOS keeps card access off and asks for
  a reboot.
- Library scans, browsing, artwork, lyrics, book details, playlists, and playback commands wait for
  these card checks. If protection is unavailable, diskOS keeps its card features off and says so;
  the stock player still starts.
- On V2.40, cold-boot card handling tries the direct mount before sending an insert event.
- First-boot setup uses only the UI built into the flashed image; the SD-card fallback copy is gone.
- Restart is temporarily removed from Settings until it can wait for card writes to finish.
- Bluetooth starts off when there is no saved diskOS preference. Saved preferences are kept.
  Turning it on from Quick Settings now waits for it to become ready.
- Home, Now Playing, and Quick Settings share the same transport controls. The play/pause icon
  responds at once. Quick Settings skips 15 s back and 30 s forward in audiobooks.
- Quick Settings allows the transport row only with five or fewer tiles enabled.
- Settings values sit below their labels, controls use the current accent colour, and search fits
  the round screen better.
- Debug Mode's description now says SSH over Wi-Fi; the USB serial shell is for developer builds.
- The installer accepts only the unmodified official V2.09, V2.28, and V2.40 firmware for install
  and build. The untested-firmware override no longer applies to them. V2.57 is refused.
- Release packaging requires the boot selector, its probe and helper, and the delete guard, and the
  image check verifies all of them and the patched boot script.

### Fixed

- Stopping card access now cancels a running scan and all artwork work. A cancelled scan keeps the
  previous library.
- Artwork cache files are flushed to the card before they are used (where the card supports it);
  artwork and playlist exports also try to flush their folder.
- Player start-up and the hand-off to stock have firmer time limits, clean up their helper
  processes, and reset signals correctly.
- Default UI's boot flag is written by a time-limited helper that reports failure.
- Bluetooth status and audio-route checks are time-limited: the check is killed along with anything
  it started, and cleanup never waits without a limit. Bluetooth shutdown no longer waits on the
  Bluetooth service. This closes one way the screen could freeze, not every possible one.
- Scan messages now tell apart refused, running, failed, and finished scans, with a count of skipped
  files. Help hints no longer replace an active message.
- Failed playback, seek, and playlist-export requests now report failure.
- The mode picker keeps showing "switching" until a mode change finishes, and clears the checkmark
  if it fails.
- The boot log keeps earlier start-up messages until it reaches its size limit.

## [1.1.2] - 2026-09-20

### Fixed

- Install now works from a plain source checkout that does not include the bundled squashfs tools:
  the installer uses a system `mksquashfs`/`unsquashfs` from `PATH` (for example from the
  `squashfs-tools` package) when the vendored copies are absent. `usbboot` and the device files
  remain bundle-only. Previously a source checkout failed with "bundled tool 'unsquashfs' not found"
  even when squashfs-tools was installed.
- Added a squashfs LZO capability check that runs before the build and in `doctor`, so a squashfs
  tool built without LZO support fails with a clear, actionable message instead of failing partway
  through the build.

### Changed

- `doctor` now labels each native tool as bundled or system, flags broken entries, and reports the
  squashfs LZO check result. Tool-not-found guidance points at the correct per-platform build step
  instead of advising a re-download.

## [1.1.1] - 2026-09-20

### Fixed

- Fixed rootfs extraction on the default case-insensitive macOS filesystem, resolving E230
  `unsquashfs ... already exists` failures from filenames that differ only in case.
  The installer automatically creates, mounts, and verifies a case-sensitive APFS scratch image
  using `hdiutil`, uses it for extraction and validation, then detaches and removes it.
  Cleanup failures are reported.
- Kept the existing build path unchanged on Linux with a case-sensitive filesystem and on
  case-sensitive macOS volumes. Validated on real macOS with `back_home.png` and `BACK_HOME.png`
  coexisting after extraction, and on Linux. macOS device flashing remains unverified end to end.

## [1.1.0] - 2026-09-20

### Added

- V2.40 firmware support, flash-tested alongside V2.09 and V2.28 on Linux x86-64.
- Album cover flow with horizontal swipe navigation, pre-baked cover sprites, and reflections.
  Dynamic album lists and a bounded sprite cache accommodate libraries with thousands of albums.
- Dedicated Books view for single-file `.m4b` audiobooks with saved listening positions, plus
  chapter navigation from Now Playing (jump to a chapter, current chapter highlighted, with titles
  and durations).
- File/folder browsing on the microSD card, with playback of selected library tracks.
  Playback uses the all-songs queue, not a folder-only queue.
- Bundled Noto Sans glyphs for Latin-extended, Greek, and Cyrillic library text.
- On-device UI source under GPL-3.0-or-later, with vendored LVGL and build instructions.
  Installer, build tooling, and documentation remain MIT licensed.

### Changed

- Increased image and writer capacity from 580 to 768 NAND blocks (96 MiB) to fit V2.40's
  roughly 88 MB stock root filesystem, without changing the partition layout.
- Shortened the conservative flash wait; flashing and verification now take about 15 minutes.
- Separated `.m4b` entries from music views and queues, including migration of existing entries.
- Refreshed the circular listening interface and browsing views.

### Fixed

- Refuse undersized or unrecognized writers before any NAND write, and check reported capacity
  after flashing to detect writer/image mismatches.
- Repad older short saved stock images into a separate copy, then validate them before restore.
- Preserve USER EQ presets changed on the stock player when reselected in diskOS.

## [1.0.0-beta]

### Added

- Initial public release for the FiiO Snowsky Disc, flash-tested with V2.09 and V2.28 on Linux x86-64.
- Circular player interface with local playback, bezel and alphabet navigation, M3U playlist import,
  and album-art dynamic colors.
- Experimental weather and Last.fm integrations.
- Graphical and command-line installer using a local Python environment.
- Local image builds from user-supplied official FiiO firmware archives.
- Mask-ROM USB flashing with a bad-block-aware writer and block verification.
- Saved-stock restore, persistent stock UI selection, one-time stock boot, and stock UI fallback.
- Opt-in SSH Debug Mode and separate public and development installation variants.
- macOS build-from-source path, unverified for release artifacts and device flashing.
- MIT-licensed installer tooling, recovery documentation, hardware notes, and third-party notices.
  The initial release distributed the UI as a binary; UI source publication followed in v1.1.0.

[1.1.3]: https://github.com/b0hemia/diskos/compare/v1.1.2...v1.1.3
[1.1.2]: https://github.com/b0hemia/diskos/compare/v1.1.1...v1.1.2
[1.1.1]: https://github.com/b0hemia/diskos/compare/v1.1.0...v1.1.1
[1.1.0]: https://github.com/b0hemia/diskos/compare/v1.0.0-beta...v1.1.0
[1.0.0-beta]: https://github.com/b0hemia/diskos/releases/tag/v1.0.0-beta
