# diskOS v1.9.4 Release Notes

**Base Upstream Version:** [b0hemia/diskos](https://github.com/b0hemia/diskos) v1.3.1 (`79a5683`)  
**Previous Version:** diskOS v1.9.3  
**Release Date:** 2026-12-29  
**Target Device:** FiiO Snowsky Disc (Ingenic X2000 SoC, Dual CS43131 Balanced DAC)

diskOS **v1.9.4** focuses on **battery life, rendering efficiency, Bluetooth idle behavior, and cold-boot reliability**. Verified on live V2.73 hardware playing 4.4 mm balanced local audio, it cuts `mq_ui` screen-off CPU by **93.5%**, drops total dual-core SoC CPU by **68%**, eliminates Bluetooth idle discovery IRQs (`0.0/s`), enables Wi-Fi Fast Power Save (`wl PM=2`, up to **86.2%** radio sleep), speeds up software rendering (**+36%** splash FPS with a **−303 KB** smaller binary), and fixes cold-boot RTC/theme loading and first-try Bluetooth auto-routing.

---

## Measured Battery & Performance Results (Live V2.73 Hardware)

| Metric | Pre-Fix Baseline | v1.9.4 Screen-Off (4.4 mm Playing) | Change |
|---|---:|---:|---:|
| **Battery current (`cw221X-bat`)** | `~226 mA` *(paused, dim `br=6`)* | **`142–160 mA`** (`579–642 mW`) | **~−66 to −84 mA** even *while playing* |
| **Real-world 4.4 mm drain** | — | **`74% → 54%` in 1h 30m** (`13.3%/hr`) | **~7.5 hr** estimated full-charge playback |
| **Total SoC CPU (2 cores)** | `26.6%` | **`8.46%`** *(paused: `2.85%`)* | **−68%** |
| **`mq_ui` CPU (1 core)** | `10.2%` | **`0.66%`** | **−93.5%** |
| **Context switches** | `5,975 / s` | **`3,282 / s`** *(paused: `981 / s`)* | **−45%** |
| **`core_timerevent` IRQs** | `2,003 / s` | **`1,446 / s`** *(paused: `304 / s`)* | **−28%** |
| **Wi-Fi (`wlan0`) PM** | `PM=0` (`0%` sleep) | **`PM=2`, `ret=50`** (`86.2%` sleep w/o SSH) | Fixed |
| **BT `uart0` / `bthostwake` IRQs** | `11–30/s` / `6–13/s` | **`0.0 / s`** / **`0.0 / s`** | **−100%** |
| **Splash software render** | `49 frames / 2415 ms` (`20.3 FPS`) | **`70–72 frames / 2437–2607 ms`** (`27.6–28.7 FPS`) | **+36–41% faster** |
| **`mq_ui` binary size** | `8,524,008` B | **`8,225,996` B** | **−298 KB** *(−305 KB vs pre-flags)* |

---

## Highlights

### 1. Wi-Fi Fast Power Save, ARP Offload & `wifi_worker` Optimization
* **Adaptive Fast PS & ARP Offload (`ui/wifi.c`, `ui/wifi_logic.h`, `ui/tests/wifi_test.c`):** Enables `wl PM=2` plus hardware ARP offload (`wl arpoe 1`, `wl arp_ol 0xf`) once DHCP settles (≥ 5 s) while lit-idle or dark, using `pm2_sleep_ret` `200 ms` (lit/active) and `50 ms` (dark-idle), with periodic `wl PM` / `wl arpoe` drift checks. Removes unsupported `wl mpc 1`.
* **Eliminated `/proc` Scan Storms:** Adds a 1-file `wifi_proc_alive()` fast path in `wifi_worker_step()`, gates network-active state on WebUI/AirPlay/Cast, and stretches dark health/wait polling from `5 s` to `30 s`.

### 2. Bluetooth Stuck Discovery, D-Bus Churn & First-Try Auto-Route Fixes
* **Stops V2.73 Always-On Discovery (`ui/bt.c`, `ui/screens.h`):** Sends RE-verified IPC `06b5000C0000` (`bt_player_stop_discovery()`) to stop stock `mq_player`'s own `StartDiscovery` session while keeping clean low-power `pscan` (no auto-off).
* **D-Bus Churn Filtering (`ui/radio_monitor.c`, `ui/names_reset.c`):** Drops `ObjectManager` from `names_reset.c`'s `dbus-monitor` and filters BLE advertisement/RSSI noise so nearby beacons do not wake `mq_ui`.
* **First-Try Auto-Route Fix (`ui/bt.c`):** Adds `found` to `bt_autoroute_poll_cb()`'s timer-resume condition and adds an 8 s `g_autoroute_grace` retry window after real `changed` events so first-try A2DP connections route automatically on the idle Home screen without opening Settings > Bluetooth.

### 3. `mq_ui` Dark-Mode Deep Idle
* Pauses hidden/dark timers (`folderbrowser.c`, `albumwall.c`, `upnext.c`, `usage.c`, `g_t_lastfm`), suppresses routine `a103` wakes while dark via `ipc_set_dark()`, relaxes dark sleep cap (`500 ms` → `3000 ms`) and Local-mode USB check (`1000 ms` → `3000 ms`), and backs off `localplayer_workmode_cb` to `5000 ms` once `done_gen == gen`.
* Preserves `g_t_status` (3 s) as the verified CS43131 I2C3 idle freeze guard.

### 4. Screen-On Efficiency (`-march=mips32r2`, Software-Draw `-O2`, Dynamic Passive FPS)
* **Compiler Flags (`ui/Makefile`):** Builds with `-march=mips32r2` across `mq_ui`, `diskos-artdec`, and `diskos-bootprobe`, plus `-O2` for `lvgl/src/draw/sw/*` and `saver.o`.
* **Dynamic Passive FPS (`ui/frame_clock.{c,h}`, `ui/main.c`):** Keeps full configured 60/30 FPS during touch/motion and for `600 ms` after interaction, then steps passive animations down to `30 FPS` (lit) / `20 FPS` (dimmed screensaver). Slows `g_t_art` fallback period from `120 ms` to `500 ms` and relaxes lit/dim idle sleep cap from `33 ms` to `250 ms`.

### 5. Rootfs `fiio_init.sh` Polling Reduction
* **2 Hz `fiio_init.sh` Wait Loop (`diskos_installer/imagebuild.py`, `tests/test_image_edits.py`):** Patches V2.73 `wait_for_app_request()` to sleep `usleep 500000` (decrementing by 5) when `checks_left >= 5`, reducing idle shell polling from `10 Hz` to `2 Hz` with `<= 500 ms` app launch latency *(applies on next USB rootfs flash)*.

### 6. Cold-Boot Startup Fixes, Linux 4.4 MIPS Pthread FPU Fix & Documentation (since v1.9.3)
* **Cold-Boot Local-RTC `+TZ` Offset Fix (`ui/main.c`, `ui/settings.c`, `ui/tests/v130_test.c`):** Fixes a reboot clock jump by the local timezone offset (e.g., `+7h` in WIB: `15:06` → `22:06`). Because this firmware keeps `/dev/rtc0` in local time while kernel `CONFIG_RTC_HCTOSYS` loads it as UTC at boot, `rtc_load_fast()` now uses a `/tmp/.diskos_rtc_loaded` marker to run `tzset()` + `mktime()` and `settimeofday(&tv, &tz)` once per boot (preserving NTP-corrected time on later UI launches in the same boot) and unlinks the marker after `tz_install()` updates `/dev/rtc0`.
* **Linux 4.4 MIPS Pthread FPU Delay-Slot Fix (`ui/main.c`):** Fixes a cold-boot `SIGSEGV` (`pc = addr = sp - 16`) that blanked the boot splash on `coldplug_thread` (and affected FP branch delay slots on any musl pthread, including in `libm`/`libc`). Calling `personality(p | READ_IMPLIES_EXEC)` under `#ifdef __mips__` before creating threads makes worker stacks `rwxp` for kernel 4.4.94's `mips_dsemul()` trampoline, keeping `-march=mips32r2` and software-draw `-O2` intact.
* **Cold-Boot Player Warning, RTC & Faster Startup (`600c93c` — `ui/charger_i2c.c`, `ui/main.c`, `ui/power.c`, `ui/settings.c`):** Eliminates the cold-boot `"Player didn't respond"` warning by gating `charger_tick()` IPC sync on `ipc_confirmed_snapshot()` with `ipc_send_automatic()` (and probe-only in `charger_cleanup()`), deferring `CHARGE_PROTECT` clearing via `charge_protect_takeover()` in `power_tick()` instead of synchronous `power_apply_charge(0)` before `ipc_start()`, and suppressing sticky error toasts while the boot splash is active. Loads `/dev/rtc0` directly via `RTC_RD_TIME` before `theme_init()` so Auto appearance picks the right light/dark variant on cold boot (with `hwclock_load_async()` fallback), removes redundant pre-splash render and shell spawns, defers `.m4b` book migration, speeds up cold-boot `0202` probes to `250 ms` (stopping on first RX), and guards the `LIGHT_LEVEL` SQL update.
* **README & Tour Refresh (`8958d2b`, `f6ffbd1` — `README.md`, `docs/TOUR.md`, `docs/tour/*.png`):** Reworked `README.md` for end-user readability, updated `docs/TOUR.md`, refreshed `apps.png`, `battery-dial.png`, `equalizer.png`, and `quick-settings.png`, and added `autoeq-settings.png`, `bt-tx-lhdc.png`, and `home-custom-wallpaper.png`.

---

## Honest Hardware & Toolchain Notes
* **`-mmsa` SIMD not enabled:** The cross-toolchain's `libc.a`/`libm.a`/`libfreetype.a` are compiled `-mfp32` (`CPR1 size: 32`), whereas `-mmsa` forces `-mfp64` (`CPR1 size: 64`).
* **`FBIOBLANK` not enabled:** Tested live on V2.73 and abandoned after triggering `i2c-1` (`cst816t`) timeouts and wedging the display.

---

## Upgrade Instructions

> [!NOTE]
> In-app Wi-Fi OTA updates replace `mq_ui` (which includes the embedded `diskos-artdec` artwork helper). The V2.73 `fiio_init.sh` `2 Hz` idle-polling improvement takes effect on the next **full USB flash**.

### Full Flash / Upgrade via USB Installer (Recommended)
Use the desktop **diskOS Installer** (Linux / macOS / Windows) with your official FiiO Snowsky Disc firmware ZIP (`V2.09`, `V2.28`, `V2.40`, `V2.57`, or `V2.73`) over mask-ROM USB. See the [Installation Guide](INSTALL.md).

### App Edition (V2.73)
`build/dist/diskos-v273-app.zip` bundles the updated `mq_ui`, `diskos-artdec`, and companion binaries.

---

## Credits & Acknowledgments

- **[b0hemia/diskos](https://github.com/b0hemia/diskos)** — Upstream diskOS project (GPL-3.0-or-later).
