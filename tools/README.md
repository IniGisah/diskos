# diskOS device tools

Host-side helper scripts for working on a diskOS device over SSH: deploy a locally built UI and
hot-reload it, and capture screenshots. These are the scripts we use for day-to-day iteration. The
full workflow (including building the binary) is in [`../docs/DEV_WORKFLOW.md`](../docs/DEV_WORKFLOW.md).

If you are an agent or a new contributor picking this up cold, read the **Device rules** section
first.

## Contents
| Script | What it does |
|---|---|
| `diskos-deploy.sh` | Push built `mq_ui`, `bluealsa`, `diskos-webd`, and web assets to the device, verify them, and hot-reload safely |
| `diskos-ota-keygen.sh` | Generate ECDSA P-256 root and leaf keypairs for custom permanent OTA updates |
| `diskos-ota-push.sh` | Sign and stage a custom `mq_ui` update to the device over Wi-Fi (permanent across reboots) |
| `diskos-shot.sh` | Capture the device screen to a PNG |
| `diskos-touch.sh` | Drive the touchscreen over SSH (tap / swipe) via the on-device injector |
| `tinj.c` | The on-device touch injector, built once and pushed (used by `diskos-touch.sh`) |

## Requirements
- `sshpass`, `ssh`, `scp` (OpenSSH), and `md5sum`
- Progress bars: `pv` (Pipe Viewer) recommended for live progress bars, with automatic `python3` fallback
- For screenshots: `python3` with Pillow (`pip install Pillow`)

## Getting access
All four device scripts (`diskos-deploy.sh`, `diskos-shot.sh`, `diskos-touch.sh`, and
`diskos-ota-push.sh`) support **both ADB (USB) and SSH (Wi-Fi)**:

- **ADB (USB):** pass `--adb` / `-a`, or set `DISKOS_ADB=1` (or `DISKOS_TRANSPORT=adb`). Optionally
  set `DISKOS_ADB_SERIAL=<serial>` when multiple devices are connected. If `DISKOS_IP` is unset and
  an ADB device is attached, the scripts **auto-select ADB**.
- **SSH (Wi-Fi):** pass `--ssh` (or set `DISKOS_TRANSPORT=ssh`), or enable **Debug Mode**
  (Settings > System) and export the IP and one-time password shown there (the password is
  regenerated on every enable and does not survive a reboot):

```sh
export DISKOS_IP=192.168.x.x       # from Debug Mode
export DISKOS_PW=xxxxxxxxxx         # from Debug Mode
```

## Deploy + hot-reload
```sh
# Over ADB (auto-detected if DISKOS_IP is unset, or force with --adb):
./tools/diskos-deploy.sh --adb ./ui/mq_ui

# Over SSH:
DISKOS_IP=... DISKOS_PW=... ./tools/diskos-deploy.sh ./ui/mq_ui
```
It stages the binary, verifies the md5, moves it into place, and hot-reloads cleanly. On V2.73
(`/usr/project/fiio_init.sh`), it feeds the watchdog and restarts `mq_player` so `fiio_init.sh`
supervises the new `/usr/data/mq_ui` directly instead of respawning `/opt/diskos/mq_ui`; on older
firmware it uses the zero-gap `setsid` swap. See [Device rules](#device-rules-read-before-poking-around)
for reboot behavior. To make a build permanent, flash it with the installer (`--ui path/to/mq_ui`).

## Screenshot

Run these screenshot and touch examples from `tools/`.
```sh
# Over ADB (uses `adb exec-out` to preserve binary framebuffer bytes):
./diskos-shot.sh --adb home.png
./diskos-shot.sh --adb --circle home.png

# Over SSH:
DISKOS_IP=... DISKOS_PW=... ./diskos-shot.sh home.png
DISKOS_IP=... DISKOS_PW=... ./diskos-shot.sh --circle home.png
```
The panel is 360x360, 32bpp BGRA, mounted rotated 180 degrees. The script reads the
first page of `/dev/fb0` (518400 bytes), reinterprets it as BGRA,
rotates 180, and saves a PNG. Passing `--circle` (or setting `DISKOS_SHOT_CIRCLE=1`) applies an
anti-aliased circular alpha mask matching the physical round bezel and documentation images.
It does not follow the active framebuffer page or the Screen Rotation setting; a capture
can show an older page or a different orientation.

## Driving the touchscreen (agent navigation)
This lets an agent navigate the UI: capture a screenshot, read the coordinate of the thing to touch,
and tap it. Coordinates are screen coordinates (0..359, top-left origin) matching the upright PNG from
`diskos-shot.sh`; the injector applies the 180-degree panel rotation for you. Use the default
Screen Rotation setting; the injector does not read that setting.

Build the injector once (any host with the Docker builder), then push it to the device:
```sh
# from ui/ where the Docker image lives, with tinj.c copied in:
docker run --rm -v "$PWD:/src" -w /src diskos-ui-builder sh -c '${CROSS}gcc -O2 -static -o tinj tinj.c'
export SSHPASS="$DISKOS_PW"    # sshpass -e reads the password from the environment, not the argv
sshpass -e scp tinj root@"$DISKOS_IP":/usr/data/tinj
sshpass -e ssh  root@"$DISKOS_IP" chmod 755 /usr/data/tinj
```

Then drive it:
```sh
DISKOS_IP=... DISKOS_PW=... ./diskos-touch.sh tap 180 116          # tap the album cover
DISKOS_IP=... DISKOS_PW=... ./diskos-touch.sh swipe 40 125 320 125  # swipe right (back / previous)
```

A typical agent loop:
```sh
./diskos-shot.sh state.png     # look at the screen
./diskos-touch.sh tap X Y      # act on it
./diskos-shot.sh state.png     # confirm the result
```

Notes and limits:
- The cst816t is MT type-B on `/dev/input/event1`. `tinj` writes 32-bit-ABI `input_event` records
  directly to that node. Physical keys (volume, play, power) are on `event0` and owned by the player,
  so this tool cannot press them; it only drives touch.
- Taps reliably wake the screen and drive list rows and swipe navigation. A small non-list button can
  occasionally be missed if press and release fall in one UI input-read cycle (the tap holds contact
  ~220 ms to avoid this). If a control resists, use a list-row equivalent or a swipe.
- On the round screen, a horizontal swipe changes pages; `y` near the center avoids the seek ring on
  Now Playing.

## Device rules (read before poking around)

- **Never kill `mq_player`.** It is the stock audio engine and it owns the SD card. Killing it frees
  the card, and the hardware MCU reboots the whole device (about 10 seconds). Only ever touch `mq_ui`.
- **The UI watchdog respawns stock if you kill `mq_ui` without relaunching.** `fiio_init.sh` runs a
  loop that does `pgrep -x mq_ui`, and busybox `pgrep -x` matches the full `argv[0]`. If you kill
  `mq_ui` and do not immediately relaunch a **detached** replacement, it respawns the stock
  `/usr/bin/mq_ui`. `diskos-deploy.sh` handles this (relaunch with `setsid </dev/null`, then prune any
  stock instance). To return to stock on purpose, just `killall mq_ui` and let the watchdog respawn it.
- **Hand-deploys are not persistent.** The S97 boot hook checks `/usr/data/mq_ui`
  against the selected signed update or the read-only flashed manifest and restores that build
  on reboot. Iterate freely; reboot to reset.

## Debugging playback / IPC
- Player log: `/usr/data/fiio/log/fiio_player.log`
- PCM state: `/proc/asound/card*/pcm*p/sub*/status` (`RUNNING` means the PCM stream is active; it does not establish audible output)
- Raw `/player` frames require a separately installed sender; the release does not bundle one.

## Notes
- The device is 2.4 GHz Wi-Fi only; SSH can blip occasionally. The scripts use short connect timeouts;
  just re-run on a transient failure.
- These scripts do not hardcode any credentials. Debug Mode passwords are per-session by design; pass
  them in through the environment as shown above.
