# diskOS v1.8.0 Release Notes

**Base Upstream Version:** [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.2.3 (`30d36f9`)  
**Previous Version:** diskOS v1.7.1  
**Release Date:** 2026-12-16  
**Target Device:** FiiO Snowsky Disc (Ingenic X2000 SoC, Dual CS43131 Balanced DAC)

diskOS **v1.8.0** brings hardware battery-preservation controls and live fuel-gauge telemetry, an AutoEQ `.txt` importer with per-device Bluetooth and per-jack wired EQ memory, live 3.5 mm / 4.4 mm headphone jack detection, manual internet NTP clock synchronization, wireless/scanner power optimizations, and updated hardware/reverse-engineering documentation verified directly on stock V2.57 hardware.

SGM41513/CW2217 register findings, AutoEQ parsing conventions, and exFAT scanning ideas in this release were inspired by and cross-checked with **[olegantonyan/discfw](https://github.com/olegantonyan/discfw)** (GPL-3.0-or-later). diskOS's NAND flasher writer (`flash/writer/`) is likewise adapted from discfw's `flasher-app/writer/`. The Wi-Fi/Bluetooth power tuning is diskOS's own.

---

## Highlights

### 1. Hardware Battery Charge Control & Live mA Telemetry (`SGM41513` + `CW2217`)
* **Direct SGM41513 Charger Control (`ui/charger_i2c.c`, `ui/power.c`, `ui/settings.c`):**
  - Added **Charge Limit** (`Off`, `60%`, `80%`, `85%`, `90%`, `95%`) via direct I2C writes to `SGM41513` (`i2c-2` `0x1a`) with a 5% recharge hysteresis window.
  - Added **Charge to 100% Once** to temporarily bypass the active limit for a single full charge cycle.
  - Added **Charge Current** limit (`ICHG`) and **Charge Temp Limit** thermal cutoff settings under **Settings > Battery & Power**.
* **Live CW2217 Fuel-Gauge Current (`ui/charger_i2c.c`, `ui/usage.c`, `ui/system.c`):**
  - Reads signed 16-bit battery current (`mA`) directly from `CW2217` (`i2c-2` `0x64` registers `0x0e..0x0f`), bypassing the stock sysfs `current_now` `0`/`1` flag.
  - Displays live signed current (`+mA` charging / `-mA` discharging) in **Battery Usage History** and **Device Info**.

---

### 2. AutoEQ `.txt` Importer & Per-Device / Per-Jack EQ Profiles
* **AutoEQ Importer (`ui/autoeq.c`, `ui/eqcustom.c`, `ui/settings.c`):**
  - Added **Import AutoEQ** under **Settings > Audio > Equalizer** to load ParametricEQ / FixedBandEQ `.txt` profiles from `/tmp/sdcard/EQ` into custom `USER1`–`USER10` PEQ slots.
  - Persists custom slot names across boots.
  - Because reverse-engineering of stock V2.57 `mq_player` (`0x45b770`) confirmed its PEQ DSP calculates peaking biquads unconditionally, importing profiles containing low-shelf or high-shelf filters shows an explicit warning dialog (**Skip** / **Approximate** / **Cancel**).
* **Per-Device & Per-Jack EQ Memory (`ui/main.c`, `ui/settings.c`):**
  - Added **Per-Device EQ** toggle to automatically remember and restore EQ presets per Bluetooth device MAC address and per wired jack (`3.5mm` / `4.4mm` / fallback wired).

---

### 3. Live 3.5 mm & 4.4 mm Headphone Jack Detection
* **Hardware Polling Alongside `mq_player` (`ui/jack_detect.c`, `ui/home.c`, `ui/system.c`):**
  - Polls verified kernel `/dev/gpio` (`pb20`, 3.5 mm SE) and `/dev/jz_adc_aux_2` (4.4 mm balanced ADC thresholds) with debounced hysteresis matching stock `mq_player`.
  - Shows a live `3.5` or `4.4` indicator badge on the **Home** status bar when plugged and an `Audio Jack` row in **Device Info**.
  - Triggers per-jack EQ profile restoration on plug/unplug events (with 4.4 mm taking precedence if both are plugged).

---

### 4. Manual Internet Time Sync & Battery Usage History Fixes
* **Manual NTP Sync (`ui/settings.c`):**
  - Added non-blocking **Sync Time Now** under **Settings > Device > Language and clock** using sequential single-sample IPv4 `ntpdate` probes (`time.cloudflare.com`, `time.google.com`, `pool.ntp.org`, `0.cn.pool.ntp.org`) and writing synchronized time to `/dev/rtc0`.
* **Battery Usage History Unset-Clock Resilience (`ui/usage.c`, `ui/usage_logic.h`, `ui/main.c`):**
  - Displays saved usage history days with a `"Clock unset"` badge instead of a blank dial when the system clock is unset (`< 1600000000`).
  - Records the first sample immediately once time syncs, recognizes CW2217 CV-phase charging current, and guards `hwclock -w` from overwriting `/dev/rtc0` with an unset 2020 clock.

---

### 5. Wireless Power, exFAT Scan & Build/CI Reliability Fixes
* **Bluetooth TX Page-Scan-Only & Inquiry Filtering (`ui/bt.c`, `ui/main.c`):**
  - Enforces `hciconfig hci0 pscan` and BlueZ `Discoverable=false` in Bluetooth TX mode (including after stock `mq_player` `06c1` initialization) and prefers BR/EDR discovery filtering with fallback.
* **Broadcom Wi-Fi Coexistence (`ui/wifi.c`, `ui/wifi_logic.h`):**
  - Enables `wl mpc 1` minimum power consumption and retains `wl PM 2` during active Bluetooth audio.
* **Faster exFAT Scanning (`ui/scanner.c`):**
  - Classifies directory entries using `d_type` before falling back to `lstat()`.
* **Linux CI Static SquashFS Build (`build/build-squashfs-static.sh`, `tests/test_squashfs_build.py`):**
  - Prefers bundled `corresponding-source/linux-squashfs-musl/` archives and adds GitHub's `madler/zlib` release mirror as fallback.

---

### 6. Verified Hardware & Reverse-Engineering Docs
* Updated `docs/HARDWARE.md` and `docs/RE_CATALOGUE.md` with live V2.57 findings: confirmed **dual** CS43131 DAC architecture (`3-0030` `/dev/cs43131` and `3-0032` `/dev/cs43131c`), jack detection ioctls/thresholds, SGM41513/CW2217 registers, and `mq_player` peaking-only PEQ DSP behavior.
* Updated `docs/PRIVACY.md` (disclosing the opt-in manual NTP sync), `docs/TOUR.md`, `README.md`, `NOTICE.md`, `CHANGELOG.md`, and `docs/README.md`.

---

## Upgrade Instructions

### In-App Over-the-Air (OTA) Update (Recommended for existing diskOS users)
If you are already running a build with the `IniGisah/diskos` OTA key (such as **v1.7.1**):
1. Connect your Disc to Wi-Fi.
2. Go to **Settings > Device > Update diskOS**.
3. Confirm download and installation of **v1.8.0**, then allow the trial boot to complete.

**Signed OTA Bundle (`v1.8.0`, 6 `diskos-ota-*` release assets):**
- **Manifest version / epoch:** `version=1.8.0`, `epoch=63`
- **`diskos-ota-mq_ui` size:** `7873244` bytes
- **`diskos-ota-mq_ui` SHA-256:** `bc6d48734b30d2634e41c81136c09dcc47d2cd86f8a516e84736e0fe07009bef`
- **Included assets:** `diskos-ota-mq_ui`, `diskos-ota-update.manifest`, `diskos-ota-update.manifest.sig`, `diskos-ota-keyauthz`, `diskos-ota-keyauthz.sig`, `diskos-ota-leafpub.pem`

### Full Flash / Fresh Install
Use the desktop **diskOS Installer** (Linux / macOS / Windows) with your official FiiO Snowsky Disc firmware ZIP (`V2.09`, `V2.28`, `V2.40`, or `V2.57`) over mask-ROM USB. See the [Installation Guide](INSTALL.md).

---

## Credits & Acknowledgments

- **[b0hemia/diskos](https://github.com/b0hemia/diskos)** — Upstream diskOS project (GPL-3.0-or-later).
- **[olegantonyan/discfw](https://github.com/olegantonyan/discfw)** — Open-source Snowsky Disc firmware project (GPL-3.0-or-later), credited as the basis of the v7 `kseg0` SPI-NAND flasher writer (`flash/writer/`, adapted from `flasher-app/writer/`) and for SGM41513/CW2217 I2C register findings, AutoEQ `.txt` import and per-device EQ concepts, exFAT `d_type` scan optimization, and hardware cross-references.
