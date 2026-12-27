# Snowsky Disc V2.09 - mq_player full command map

Dispatch entry = `{tag_str_ptr, handler_thunk_ptr}` (8B); thunks tail-jump via GOT to the real handler.
The addresses and V/I/U annotations in the tables are from the V2.09 binary:
**V** = identified from strings/handler; **I** = family inference; **U** = unknown.
The concrete command descriptions below take precedence over family labels.
Frames start with `TAG(4) + TOTAL_LEN(4hex)`; `TOTAL_LEN` includes the header.
Most setters add `VALUE1(4hex)` and an optional payload. Some command classes
add another value field; the state request `02020008` has no value field.

<a id="source--work-mode-switch---0657-corrected-supersedes-close-player-reading"></a>

## SOURCE / WORK-MODE SWITCH - 0657
`0657` switches audio source; payload = integer mode index (jump table @0x6736b0).
Frame = `0657000C000<hex>`. V2.40 mode table contributed by zmd22
([discussion #6](https://github.com/b0hemia/diskos/discussions/6)):

| Frame | Mode | Result |
|---|---|---|
| `0657000C0001` | 01 | USB DAC |
| `0657000C0002` | 02 | Optical out |
| `0657000C0006` | 06 | Bluetooth sink |
| `0657000C0007` | 07 | Bluetooth streaming |
| `0657000C0008` | 08 | **Local playback** (local recovery frame) |
| `0657000C0009` | 09 | Roon |
| `0657000C000A` | 0A | **AirPlay** (RAOP listener on port 5000) |
| `0657000C000B` | 0B | AirPlay + DLNA (5000 and 33291) |
| `0657000C000C` | 0C | DLNA (49494) |

Network receivers require WLAN and multicast discovery between sender and receiver;
client isolation on a router or phone hotspot can prevent discovery. `0642` is the
USB-gadget selector, not a network-receiver control. In diskOS it selects local (0),
storage (1), USB DAC (2), or USB host audio (5). These selector values are distinct
from the player's internal `USB_MODE` enum.

<a id="play-mode---0102-ground-truth-captured-from-stock-ui-2026-06-25"></a>

## PLAY-MODE - 0102
`0102` sets local play mode. Frame = `0102000C000<v>`. The stock UI cycles 0->1->2->3->4->0:

| value | frame | stock icon | mode |
|---|---|---|---|
| 0 | `0102000C0000` | ->-> (two arrows) | Sequential (play in order) |
| 1 | `0102000C0001` | <-> (crossed)    | Shuffle (random) |
| 2 | `0102000C0002` | repeat with "1"     | Repeat One (single loop) |
| 3 | `0102000C0003` | repeat (loop)       | Repeat All (list loop) |
| 4 | `0102000C0004` | "1" + arrow    | Single (play one track, stop) |

diskOS sends this through `ui_set_workmode()` in `ui/main.c`.

<a id="live-tested-ground-truth"></a>

## Action commands
| tag | meaning |
|---|---|
| 0100 | Play by list (list_type + start index)  [verified]: 1=all songs, 2=artist, 3=album, 7=folder scope, 10=genre |
| 0102 | Play mode `0102000C000<0..4>` (seq/shuffle/repeat-one/repeat-all/single)  [verified] stock-captured 2026-06-25 |
| 0103 | Seek (ms); frame `01030010<8hex milliseconds>`  [verified] live 2026-06-25 (pos jumped to target) |
| 0104 | Favorite toggle (current song) |
| 0201 | Transport play/pause toggle (VALUE1-driven) - verified NOT Roon-specific |
| 0202 | Request current state; frame `02020008` |
| 0622 | Stock scan command; on V2.09 it does not populate song.db. diskOS uses its own scanner. |
| 0657 | Source switch |
| 0666 | Output route (handler 0x461e74): 2=BTSRC, 3=USB host audio, 4=SPDIF, 6=local DAC. V2.09/V2.40/V2.57 confirmed. |
| 0715 | Volume absolute 0-120  [verified] 2026-06-25 |

## IPC Playback Synchronization (Rapid Track Skipping)
When switching tracks rapidly (or jumping lists), `mq_player` emits intermediate asynchronous status replies
on `/ui` with outdated song IDs and duration tags. diskOS uses `ipc_set_quiet()` and `ipc_player_ready()`
to filter out stale intermediate frames until the player acknowledges the new playback command, preventing
track title and duration mismatches (e.g. displaying song A while playing song B).

<a id="bt-audio-output-transmit-to-a-bt-speaker-a2dp-source---verified-working-2026-08-03"></a>

## BT AUDIO OUTPUT (transmit to a BT speaker, a2dp-source)
Route-to-BT sequence (`ui_route_bt()`, MAC = connected speaker, uppercased):

```text
0666000C0006   PRE-STOP: normalize local output state first
0642000C0000   reset USB gadget selector to local/no-export
0657000C0008   local work mode
06c1000C0000   start player BT-init thread (async on cold start)
0666000C0002   route: BT source
0657000C0008   local work mode again
06b3001D0000<MAC>   select SBC + 17-character MAC payload
0715000C<vol>  volume (4 hex digits)
```

**Do not skip the local pre-stop.** A direct switch to BT can leave the player's
shadow output and DAC flag inconsistent, causing `mq_player` to crash, release the
SD card, and trigger an MCU reboot. `06b3` also requires `06c1` initialization to
finish. Play with `0100...` after routing. Return to local output with
`0666000C0006` followed by `0657000C0008` (`ui_route_analog()`).

diskOS starts BlueALSA via the `/opt/diskos/bin/bluealsa` interceptor wrapper (which resolves ahead of `/usr/bin/bluealsa`), delegating to the first executable `bluealsa-custom` in `/usr/data/bin/bluealsa-custom`, `/usr/data/bluealsa-custom`, or `/opt/diskos/bin/bluealsa-custom` (or stock `/usr/bin/bluealsa` as fail-closed fallback):
- **Supported Codecs**: `SBC`, `AAC`, `aptX`, `aptX-HD`, `LDAC`, and `LHDC-V5` on both **A2DP-source** (transmitting to headphones/speakers) and **A2DP-sink** (Bluetooth Receiver mode from smartphones/PCs).
- **Dynamic Linking & LHDC-V5**: `bluealsa-custom` dynamically links against diskOS-bundled standalone `libfreeaptx`-backed `libaptx.so` and `libaptxHD.so` (via `LD_LIBRARY_PATH` in `/opt/diskos/bin/bluealsa`) plus on-device `/usr/lib/libldacBT_enc.so.2`. Stock `/usr/lib/libaptx.so` and `libaptxHD.so` are `openaptx-ffmpeg-1.3.2` wrappers whose `libavcodec.so.58` dependency lacks `aptx`/`aptx_hd` decoders, and stock `/usr/lib/libaptx-4.2.2.so` / `libaptxHD-1.0.0.so` are encoder-only. For `aptX-HD` and 24-bit `LHDC-V5`, `bluealsa-custom` uses `BA_TRANSPORT_PCM_FORMAT_S32_4LE` so stock `mq_player` allocates 8 bytes/frame (`S32_LE`) instead of overflowing its 6 bytes/frame `S24_3LE` buffer. `LHDC-V5` statically embeds `WillyBilly06/LHDC-V5-Encoder` and `WillyBilly06/LHDC-V5-Decoder` (Apache-2.0): RX verified up to 192 kHz / 24-bit, TX verified up to 192 kHz / 24-bit @ 500 kbps default (optional `/usr/data/bt_lhdc_quality` and `/usr/data/bt_lhdc_tx_rate` overrides). RX sets `LHDC_RATEPOW=0.8882` so the decoder's +0.79 dB 192 kHz trim plus its ~+0.56 dB reconstruction gain do not clip loud high-frequency content (about -1.35 dB at 192 kHz, -0.67 dB at 96 kHz, no change at 44.1/48 kHz). `/opt/diskos/bin/bluealsa-cli` reports `Selected codec: LHDC-V5` as `LDAC` only when called by stock `mq_player` (`info`) so `mq_player`'s hardcoded codec parser opens the stream.
- **Low Latency Mode**: When `/usr/data/bt_rx_ll` is set to `1` (via **Settings > Bluetooth > Low Latency Mode**), the wrapper locks receiving to `--codec=sbc` (all other codecs including `LHDC-V5` explicitly disabled), eliminating buffer lag (~80-120ms total latency) for video and mobile gaming. Codec fallback metadata reads `/usr/data/bt_rx_codec` when live `bluealsa-cli info` is unavailable.
- **Live Codec Observation & Non-Blocking Negotiation**: `ui/bt_codec_observe.c` and `ui/bt_prepare.c` probe BlueALSA capabilities off-thread, invoke `bluealsa-cli codec` when switching source codecs (with graceful fallback to the best supported codec), and send matching `06b3001D<idx><MAC>` frames (for SBC/AAC/LDAC) without blocking the LVGL thread. Persistent pairing uses daemonized `bt-agent -c NoInputNoOutput -d`.
- **Receiver Device Management & Control Commands**:
  - *Connection reconciliation & UI*: Mode 2 renders on `SCR_NOWPLAYING` (`bt_view_tick` in `ui/ui.c`) backed by `ui/modelock.c` and `ui/bt_rx_logic.h`, reconciling live BlueALSA `/a2dpsnk/` or `/a2dp-sink/` PCMs, `hcitool con` ACL handles, and BlueZ `Device1.Connected` (ignoring stale `/usr/data/fiio/bt_state`).
  - *Single-path AVRCP control*: Transport buttons dispatch once per tap asynchronously via `org.bluez.MediaControl1` (falling back to `MediaPlayer1`, and only to `0201000C0000..0002` `/player` IPC if D-Bus fails). In TX mode, `diskos-avrcpd` suppresses `/player` mqueue fallbacks whenever `/tmp/.diskos_bt_rx` or `SUSPEND`/`MODE:RX` is active.
  - *Force-Connect / Disconnect / Forget / Pairing*: Non-blocking background `dbus-send` / `bluetoothctl` / `hciconfig` sequences managed via `rx_bg_system()`, filtering paired sources via `Audio Source` UUID (`0000110a`) and `Class`.

## BT RECEIVING TO EXTERNAL USB DAC (phone -> Disc A2DP sink -> USB DAC)
Added in diskOS Source as **BT to USB DAC** (stored as `bt_rx_usb_out=1`). The BT receiving path is unchanged (BlueALSA `a2dp-sink` + `mq_player` work mode 6); only the output device and USB gadget differ:

```text
0818000C0000   (same BT sink preparation as plain Bluetooth Receiving)
0666000C0003   route: out_dev = 3 (USB_HOST)
0642000C0005   gadget selector 5: DWC2 host mode + 5V VBUS (same as USB Audio)
0657000C0006   work-mode 6 (BT sink)
```

`mq_player` stores output device (`0666`), USB gadget selector (`0642`) and work mode (`0657`) in separate fields. Its output applier selects the USB host configuration when gadget = 5 and out_dev = 3, even while work mode is BT sink. On V2.73 the same handlers are still present; the combined `06d5000C0003` is not used for this route because it resets the gadget selector to 0. **Route sequence is RE-verified against V2.73 `mq_player`, but end-to-end audio was not verified on hardware in this change (needs a USB DAC on the USB-C port).** The plain Bluetooth Receiving row clears `bt_rx_usb_out` and restores the internal DAC route (`0642 0`, `0657 6`).

## USB DAC OUTPUT (transmit digital audio to an external USB DAC) - [verified] WORKING (2026-09-29)
Reverse-engineered from stock V2.40/V2.57 firmware (`mq_ui` and `mq_player` host mode handler). In stock firmware this is named "USB AUDIO" under Working Mode. In diskOS this is exposed as "USB Audio" (mode 4 under Working Mode).

Working route-to-USB-DAC sequence:
```
0666000C0003   route: out_dev = 3 (USB_HOST)
0642000C0005   gadget selector 5: switches DWC2 to USB host mode, powers 5V VBUS via SGM41513 OTG boost, probes /proc/asound/cards for USB-Audio
0657000C0008   work-mode 8 (LOCALPLAYER playback engine)
```
Reverse (USB-DAC->local analog) = `0666000C0006`, `0642000C0000`, `0657000C0008`.
Local playback and playlists route directly to the external USB DAC over USB-C OTG.

### Sudden Disconnect and Reconnect Mechanics (verified against mq_player V2.57)
- **Sudden Disconnect**:
  - `mq_player` listens on kernel netlink uevents (`uevent_handler.c:0x4f3780`).
  - When card 1 (`USB-Audio`) is removed, `on_usb_audio_remove` (`0x4f38e0`) executes:
    1. Stops audio streaming immediately via `audio_track_stop()` (`0x456200`).
    2. Switches output device to `USB_HOST_NULL` (`out_device = 7`, `0x47bf24`).
    3. Closes ALSA mixer (`snd_mixer_close` @ `0x47e2f0`).
    4. Sends IPC notification `a60a000C0213` (TIP_INFO_EVENT 531 = USB DAC disconnected) to `/ui`.
  - In `diskOS`:
    - Caught via `a60a 0213` (or 200 ms procfs fallback).
    - UI marks playback paused, clears active playstate, and toasts `"USB DAC disconnected"`.
    - Play commands while disconnected are blocked with toast `"USB DAC not connected"`.
- **Reconnect**:
  - When a USB DAC is plugged back in, `on_usb_audio_add` (`0x4f39c4`) executes in `mq_player`:
    1. Re-binds output device back to `USB_HOST` (`out_device = 3`).
    2. Reopens ALSA mixer and sound device.
    3. Sends IPC notification `a60a000C0212` (TIP_INFO_EVENT 530 = USB DAC connected) to `/ui`.
  - In `diskOS`:
    - Caught via `a60a 0212` (or 200 ms procfs fallback).
    - UI toasts `"USB DAC connected"` and preserves the paused track position.
    - A standard Play tap (`0201` toggle) unpauses and resumes playback smoothly from the exact position.

## Table A @0x7c9d30 - 131 entries (terminator 0x7ca148)
| tag | thunk | meaning | conf |
|---|---|---|---|
| 0802 | 0x411790 | get total song count (SELECT count(*) FROM SONG) | V |
| 0620 | 0x4117b0 | get WIFI MAC (/usr/data/fiio/nb.txt) | V |
| 0710 | 0x4117d0 | network/wifi getter | I |
| 0711 | 0x4117f0 | set max volume (0-120) | V |
| 0712 | 0x411810 | network/wifi op | I |
| 0713 | 0x411830 | channel balance: center=0000; sides=00NN/01NN | V |
| 0714 | 0x411850 | network/wifi op | I |
| 0715 | 0x411870 | set absolute volume (0-120) | V |
| 0716 | 0x411890 | network/wifi op | U |
| 0601 | 0x4118b0 | media getter | U |
| 0651 | 0x4118d0 | media getter/setter | U |
| 0602 | 0x4118f0 | media getter | U |
| 0652 | 0x411910 | media getter/setter | U |
| 0606 | 0x411930 | media DB getter | I |
| 0656 | 0x411950 | media DB getter/setter | I |
| 0603 | 0x411970 | media DB getter | I |
| 0653 | 0x411990 | DAC filter (0-5) | V |
| 0604 | 0x4119b0 | media DB getter | I |
| 0654 | 0x4119d0 | media DB getter/setter | I |
| 0605 | 0x4119f0 | media query -> reply ([PLAY] send) | V |
| 0655 | 0x411a10 | media DB getter/setter | I |
| 0608 | 0x411a30 | media DB getter | I |
| 0658 | 0x411a50 | media DB getter/setter | I |
| 0611 | 0x411a70 | media DB getter | I |
| 0661 | 0x411a90 | media DB getter/setter | I |
| 0612 | 0x411ab0 | media DB getter | I |
| 0662 | 0x411ad0 | media DB getter/setter | I |
| 0613 | 0x411af0 | media DB getter | I |
| 0663 | 0x411b10 | media DB getter/setter | I |
| 0609 | 0x411b30 | media DB getter | I |
| 0659 | 0x411b50 | media DB getter/setter | I |
| 0615 | 0x411b70 | media DB getter | I |
| 0665 | 0x411b90 | media DB getter/setter | I |
| 0614 | 0x411bb0 | media DB getter | I |
| 0664 | 0x411bd0 | media DB getter/setter | I |
| 0607 | 0x411bf0 | media query -> reply ([PLAY] send) | V |
| 0657 | 0x411c10 | source/work-mode switch; includes shared teardown | V |
| 0801 | 0x411c30 | playback/system getter | I |
| 0702 | 0x411c50 | wifi/network getter | I |
| 0703 | 0x411c70 | wifi/network getter | I |
| 0704 | 0x411c90 | get wifi scan list | V |
| 0705 | 0x411cb0 | connect wifi (psid/passwd) / SET_POWER_DOWN_TO_MCU | V |
| 0706 | 0x411cd0 | wifi/network op | I |
| 0707 | 0x411cf0 | wifi/network op | U |
| 0708 | 0x411cf0 | wifi/network op | U |
| 0639 | 0x411d30 | media-info query -> reply a639 | V |
| 0689 | 0x411d50 | **EQ PRESET SELECT** - invokes 21-way preset engine 0x449544 (via 0x4961bc), updates rate caps, replies a639. NOT a media-info query. | V |
| 0690 | 0x411d70 | media-info query -> play-send | V |
| 0675 | 0x411d90 | get EQ/PEQ (gain/filterType/frequency/loading) | V |
| 0626 | 0x411db0 | EQ getter (family) | I |
| 0627 | 0x411dd0 | EQ getter | I |
| 0677 | 0x411df0 | EQ getter/setter | I |
| 0628 | 0x411e10 | EQ getter/setter (PEQ) | I |
| 0678 | 0x411e30 | SET PEQ band (filterType/frequency/gain/qValue) | V |
| 0629 | 0x411e50 | EQ getter/setter | I |
| 0630 | 0x411e70 | get EQ (gain/filterType/frequency/loading) | V |
| 0803 | 0x411e90 | playback/system getter | I |
| 0724 | 0x411eb0 | system/OTA op | I |
| 0720 | 0x411ed0 | OTA/network (killall wget, ip route, wlan0) | V |
| 0624 | 0x411ef0 | mount/storage path (mnt/) | V |
| 0622 | 0x411f10 | stock scan command; does not populate song.db on V2.09 | V |
| 0800 | 0x411f30 | write wpa_supplicant.conf (country=%s) | V |
| 0623 | 0x411f50 | system getter | I |
| 0616 | 0x411f70 | media/system getter | I |
| 0a51 | 0x411f90 | extended command (only 0aXX tag) | I |
| 0634 | 0x411fb0 | media-info query -> play-send | V |
| 0684 | 0x411fd0 | memory playback: 0=Off, 1=Position, 2=Song | V |
| 0725 | 0x411ff0 | system/OTA op | I |
| 0617 | 0x412010 | media/system getter | I |
| 0667 | 0x412030 | media getter/setter | I |
| 0621 | 0x412050 | DROP DB tables (SONG/MY_LOVE/PLAY_LIST) | V |
| 06a0 | 0x412070 | BT/media getter | I |
| 06a1 | 0x412090 | BT/media getter | I |
| 06a3 | 0x4120b0 | BT/media getter | I |
| 0640 | 0x4120d0 | media getter/setter | I |
| 0644 | 0x4120f0 | media getter/setter | I |
| 0643 | 0x412110 | media op | U |
| 06a2 | 0x412130 | BT/media getter | I |
| 06b1 | 0x412150 | BT sample-rate param (->0x496ac4->change_rate_set_params 0x40d4d8; VALUE1 selects 44100/48000/82000?/96000) | V |
| 06b2 | 0x412170 | BT bit-depth param (->0x496b58->change_format_set_param 0x40d66c; 16/24/32-bit) | V |
| 06b3 | 0x412190 | **BT CODEC SELECT** (->0x496bb8->worker 0x40eaf4): VALUE1 0=SBC 1=AAC 2=LDAC-mob 3=LDAC-std 4=LDAC-high. Stock's connect callback sends `06b3<len>000X<MAC>` (X=persisted BT_CODEC, MAC as ignored-by-worker payload for frame-shape). diskOS routes with `06b3001D0000<MAC>` (SBC), then may select another codec on V2.57. Worker requires `06c1` BT-init done first (else no-ops). | V |
| 06b4 | 0x4121b0 | LDAC **quality** only (->0x496c94->0x40dbe8 via /usr/data/bt_pipe_recv): VALUE1 0=mobile 1=standard 2=high. Does NOT select SBC or set rate. | V |
| 06b6 | 0x4121d0 | BT op | I |
| 06b7 | 0x4121f0 | BT get paired addr+name | V |
| 06b8 | 0x412210 | BT send connected device list | V |
| 06c3 | 0x412230 | BT op | I |
| 06c2 | 0x412250 | BT op | I |
| 06c0 | 0x412270 | BT trust/power (trust/power off/hci down) | V |
| 06c4 | 0x412290 | BT disconnect/remove (bluetooth.db) | V |
| 06c5 | 0x4122b0 | BT op | I |
| 06c1 | 0x4122d0 | start BT initialization thread | V |
| 0679 | 0x4122f0 | media getter/setter | I |
| 0666 | 0x412310 | output route (2=BT source, 4=SPDIF, 6=local DAC) | V |
| 06b5 | 0x412330 | BT op | I |
| 0804 | 0x412350 | playback/system getter | I |
| 0805 | 0x412370 | playback/system op | U |
| 0701 | 0x412390 | wifi init/restart (init_wifi; killall udhcpc/wpa) | V |
| 0700 | 0x4123b0 | close network card (network.c) | V |
| 0808 | 0x4123d0 | playback/system getter | I |
| 0813 | 0x4123f0 | playback/system getter | I |
| 0816 | 0x412410 | playback/system getter | I |
| 0818 | 0x412430 | playback/system getter | I |
| 0817 | 0x412450 | playback/system getter | I |
| 0811 | 0x412470 | playback/system getter | I |
| 0809 | 0x412490 | playback/system getter | I |
| 0815 | 0x4124b0 | set MEMORY_PLAY position (UPDATE ... POSITION) | V |
| 0810 | 0x4124d0 | playback/system getter/setter | I |
| 0812 | 0x4124f0 | DRE: 0=On, 1=Off | V |
| 0806 | 0x412510 | playback/system getter | I |
| 0645 | 0x412530 | V2.09 gain: 0=Low, 1=High; V2.28/V2.40/V2.57 use 0649 | V |
| 0646 | 0x412550 | media getter/setter | I |
| 0807 | 0x412570 | playback/system getter | I |
| 0660 | 0x412590 | media op | U |
| 0610 | 0x4125b0 | media op | U |
| 0687 | 0x4125d0 | media getter | I |
| 0637 | 0x4125f0 | media op | U |
| 0814 | 0x412610 | playback/system getter/setter | I |
| 0642 | 0x412630 | USB-gadget selector | V |
| 0641 | 0x412650 | media-info query -> play-send | V |
| 0618 | 0x412670 | media op | U |
| 0668 | 0x412690 | media op | U |
| 0619 | 0x4126b0 | media op | U |
| 0669 | 0x4126d0 | media op | U |
| 0722 | 0x412710 | OTA update (wget ota_patch_user.json) | V |
| 0820 | 0x412730 | set key SINGLE-click action | V |
| 0821 | 0x412750 | set key DOUBLE-click action | V |
| 0822 | 0x412770 | set key LONG-press action | V |
| 06b9 | 0x4126f0 | BT op | U |
| 0647 | 0x412790 | set gapless | V |
| 0648 | 0x4127b0 | set artist_class_type | V |
| 0649 | 0x4127d0 | system-config op | U |

## Table B @0x7ca150 - 75 entries (terminator 0x7ca3a8); many NULL=unimplemented
| tag | handler | meaning | conf |
|---|---|---|---|
| 0425 0435 0445 | NULL | unimplemented | V |
| 0501 | 0x4130f0 | media/thumb type (png/gif/mp4) -> a501/a60a | I |
| 0105 | 0x413110 | emits a102 (status/ack) | I |
| 0202 | 0x413130 | request current state | V |
| 0599 | 0x413150 | system/version (-> a599) | I |
| 0401 | 0x413170 | boolean setter -> a401 | I |
| 0411 0450 0451 0452 0453 | NULL | unimplemented (04xx settings) | V |
| 0402 | 0x413190 | boolean setter -> a402 | I |
| 0416 0460 0461 0462 | NULL | unimplemented | V |
| 0403 | 0x4131b0 | boolean setter -> a403 | I |
| 0410 0470 0471 0473 0474 | NULL | unimplemented | V |
| 0404 | 0x4131d0 | setter -> a404 | I |
| 0417 0480 0481 0482 | NULL | unimplemented | V |
| 0405 0418 0419 0420 0421 0422 | NULL | unimplemented (replies declared) | V |
| 0406 | 0x4131f0 | setter -> a406 | I |
| 0426 0407 | NULL | unimplemented | V |
| 0502 | 0x413210 | 05xx misc -> a502 | I |
| 0201 | 0x413230 | Transport play/pause toggle (generic, VALUE1-driven -> 0x419ff4) | V |
| 0102 | 0x413250 | local play mode (0-4) | V |
| 0104 | 0x413270 | favorite toggle | V |
| 0111 | 0x413290 (GOT0) | unimplemented stub | V |
| 0112 | 0x4132b0 | playlist: add song (playlist idx, song_path) | V |
| 0115 | 0x4132d0 | add to custom list | V |
| 0113 | 0x4132f0 | love-list delete | V |
| 0114 | 0x413310 | custom-list delete | V |
| 0116 | 0x413330 | playlist op (list mutation) | I |
| 0203 | 0x413350 | NAS op (shares worker w/0412) | I |
| 0412 | 0x413370 | -> reply a412 | I |
| 0413 | 0x413390 | album query (unknown_album) -> a413 | V |
| 0414 | 0x4133b0 | style/genre query (unknown_style) -> a414 | V |
| 0415 | 0x4133d0 | query w/ strcmp -> a415 | I |
| 0465 | 0x4133f0 | -> a465 | I |
| 0495 0496 0497 0498 | NULL | unimplemented | V |
| 0408 | 0x413410 | file/folder browse (mnt/, path build) -> a408 | V |
| 0490 0491 0409 | NULL | unimplemented | V |
| 0117 | 0x413490 | playlist reorder/move (src_list/dst_list) | V |
| 0463 0464 0483 0484 | GOT0 | unimplemented stubs | V |
| 0210 | 0x4134b0 (GOT0) | NAS stub | V |
| 0211 | 0x4134d0 (GOT0) | NAS (json_data, /tmp/nas/) stub | V |
| 0212 0213 0214 | GOT0 | NAS folder op stubs | V |
| 0103 | 0x413430 | seek (ms) | V |
| 0100 | 0x413450 | MAIN PLAY (jumptable @0x650e2c by list_type; unknown_artist) | V |
| 0101 | 0x413470 (GOT0) | unimplemented stub (a101 declared) | V |

## MCU / SPI name-commands (hw_ctrl.c @0x48d0b8, over internal SPI to MCU)
GET_FIRMWARE_VERSION ; GET/SET_DEVICE_MAX_VOL ; GET/SET_BALANCED_VOL ; REPORT/READ_DEVICE_VOL ; SET_DEVICE_VOL ;
REPORT_LCD_ACTION ; GET/SET_INPUT_MODE ; SET_OUTPUT_MODE ; SET_GAIN ; GET/SET_DAC_FILTER ; SET_USB_MODE ;
GET/SET_EQ_PRE ; GET/SET_EQ_PARAMETER ; SET_EQ_RESET ; SAVE_EQ/RESAVE_EQ ; SET/REPORT_AUDIO_FORMAT ;
MCU/ARM_REPORT_STATUS ; SET_FACTORY ; ENTER_MCU_UPDATE_MODE/REPORT_UPDATE_STATUS ;
GET/SET_ZERO_DATA_DETECT_TIME + ZERO_DATA_STATUS ; SET_MCU_POWER ; SET_MUTE ;
SET_STATUS_TO_MCU/SET_POWER_DOWN_TO_MCU (shutdown, 63 call sites) ; BT_REPORT_RATE/STATE/CODEC_TO_MCU

## sysconfig-key setters (system_c... @0x488000)
RGB_COLOUR ; TRIGGER_IN ; SYS_THEME ; LANGUAGE ; USB_MODE ; NETWORK_MODE ; EQ_TYPE ; MAX_VOL ; BALANCE_VOL ;
POWER_SAVE ; FILTER_TYPE ; PLAY_MODE ; FOLDER_JUMP ; PLAY_GAP ; INPUT_MODE ; VOL_KNOB_MODE ; OTA_CFG ;
PO_PRE_VOL ; PO_VOL ; PRE_VOL ; TREBLE ; BASS ; LO_DISABLE ; OS_MODE ; DSD_DECODE

## Reply frames
~102 `axxx` player->UI frames. Known: a639=EQ data, a706=net status, a1=position, a2=state, a714=volume, aa1b=UAC srate, a644=now-playing JSON, a704/a705=wifi status, a6c*=BT. Most undocumented.

## V2.73 Additions (Verified from Official `SNOWSKY_DISC_update_20261216_v273.zip`)
All 40 existing V2.57 `mq_player` IPC tags retain identical handler bindings in V2.73 Table A (`0x008849d0`). New V2.73 interfaces:

- **Custom EQ Name Sync (`0677` / `0627`)**:
  - `0677` (`SET_MULTI_EQ_NAME`) frame: `067700200000<start2><end2><16-hex-ASCII>` (`start = end = (slot - 107) & 0xFF`, so `USER1` = `0xA0` .. `USER10` = `0xA9`; 8 ASCII bytes padded with `0x20`). Verified from V2.73 `mq_ui@0x46e940..0x46e9f4`.
  - Updates `PEQ.STYLE_NAME` for stock UI and FiiO LINK sync.
- **Third-Party App Handover (`/run/fiio-apps/launch`)**:
  - Registry: `/usr/data/fiio/third_party_apps.json` (JSON array of `{path, name, icon, self_audio, power_manage, long_press_exit}` where the last 3 are booleans).
  - Launch request: atomic 4-line file `/run/fiio-apps/launch`: `<exec_path>\n<self|managed>\n<y|n>\n<y|n>\n`.
  - `fiio_init.sh` stops the UI + `mq_player` (`stop_fiio handover`), runs `mq_player --app ./<exec> <audio> <power> <longpress>` while feeding `cmd_watchdog`, and calls `start_fiio third_party_return` on exit.
- **Power-Off Charging (`S22chargeanim` + `/usr/data/power_off_mark`)**:
  - V2.73 `mq_player` writes `/usr/data/power_off_mark` inside `echo_sys_control.c` prior to `poweroff -f`; `/etc/init.d/S22chargeanim` runs `/usr/bin/charge_anim` at boot before `S96`/`S97`/`S98`.
- **Custom Home Background**:
  - Image: `/usr/data/fiio/system_background.png` (360×360 PNG).
  - Config: `/usr/data/fiio/system_background.conf` (`<enabled 0|1> <overlay_pct>`).
- **DSD256 / D2P**:
  - `SYSCONFIG.DSD_MODE` is managed internally by V2.73 `mq_player` (`DSD_MODE_D2P` / `init_dsd2pcm_params`); no separate IPC setter tag is bound in Table A (`0651`/`0652` are NULL, `0655` is `LIGTH_ON_TIME` key 6).
