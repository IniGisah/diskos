#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 diskOS contributors
# diskos-deploy.sh - push locally built diskOS binaries (mq_ui, diskos-webd, scripts, web assets)
# to the device over ADB or SSH and hot-reload them safely.
#
# This is for iterating on UI and Web UI changes. A hand-deployed binary reverts to the flashed build on the
# next reboot (that is intentional). To bake a build in permanently, flash it with the installer.
#
# Usage:
#   ./tools/diskos-deploy.sh [--adb|--ssh] [path/to/mq_ui]
#   DISKOS_ADB=1 ./tools/diskos-deploy.sh [path/to/mq_ui]
#   DISKOS_IP=<device-ip> DISKOS_PW=<password> ./tools/diskos-deploy.sh [path/to/mq_ui]
#
# Transport selection:
#   --adb / -a or DISKOS_ADB=1 or DISKOS_TRANSPORT=adb   -> force ADB (optional DISKOS_ADB_SERIAL)
#   --ssh or DISKOS_TRANSPORT=ssh                        -> force SSH
#   (default, when DISKOS_IP is unset)                   -> auto-use ADB if a device is connected, else SSH
#
# Requires: adb (for ADB) or sshpass + ssh (for SSH), md5sum.
set -euo pipefail

TRANSPORT="${DISKOS_TRANSPORT:-}"
if [ "${DISKOS_ADB:-0}" = "1" ]; then TRANSPORT="adb"; fi
BIN=""

while [ $# -gt 0 ]; do
  case "$1" in
    --adb|-a) TRANSPORT="adb"; shift ;;
    --ssh)    TRANSPORT="ssh"; shift ;;
    -h|--help)
      sed -n '2,20p' "$0"
      exit 0
      ;;
    -*)
      echo "Unknown option: $1" >&2
      exit 2
      ;;
    *)
      if [ -z "$BIN" ]; then BIN="$1"; fi
      shift
      ;;
  esac
done

ADB=(adb)
if [ -n "${DISKOS_ADB_SERIAL:-}" ]; then ADB=(adb -s "$DISKOS_ADB_SERIAL"); fi

if [ -z "$TRANSPORT" ]; then
  if [ -z "${DISKOS_IP:-}" ] && command -v adb >/dev/null 2>&1 && \
     [ "$("${ADB[@]}" get-state 2>/dev/null || true)" = "device" ]; then
    TRANSPORT="adb"
  else
    TRANSPORT="ssh"
  fi
fi

if [ "$TRANSPORT" = "adb" ]; then
  command -v adb >/dev/null 2>&1 || { echo "ERROR: adb not found" >&2; exit 1; }
  state="$("${ADB[@]}" get-state 2>/dev/null || true)"
  [ "$state" = "device" ] || { echo "ERROR: no ADB device connected (adb get-state: ${state:-none})" >&2; exit 1; }
  TARGET_DESC="adb${DISKOS_ADB_SERIAL:+ ($DISKOS_ADB_SERIAL)}"
else
  if [ -z "${DISKOS_IP:-}" ]; then
    read -rp "Enter device IP (shown in Debug Mode / Web UI): " DISKOS_IP
  fi
  IP="${DISKOS_IP:?set DISKOS_IP to the device IP}"
  if [ -z "${DISKOS_PW:-}" ]; then
    read -rsp "Enter device SSH password: " DISKOS_PW
    echo ""
  fi
  export SSHPASS="$DISKOS_PW"
  # password via SSHPASS (sshpass -e), not the command line, so it is not visible in the process list.
  SSH=(sshpass -e ssh -o StrictHostKeyChecking=accept-new -o ConnectTimeout=8 -o LogLevel=ERROR)
  TARGET_DESC="root@$IP"
fi

if [ -z "$BIN" ]; then
  if [ -f "ui/mq_ui" ]; then BIN="ui/mq_ui"
  elif [ -f "./mq_ui" ]; then BIN="./mq_ui"
  elif [ -f "payload/mq_ui" ]; then BIN="payload/mq_ui"
  else echo "binary not found: please build ui/mq_ui or pass path" >&2; exit 1
  fi
fi
[ -f "$BIN" ] || { echo "binary not found: $BIN" >&2; exit 1; }

BIN_SIZE="$(wc -c < "$BIN" | tr -d ' ')"
BIN_SIZE_MB="$(awk -v s="$BIN_SIZE" 'BEGIN { printf "%.2f", s / 1048576 }')"
MD5="$(md5sum "$BIN" | cut -d' ' -f1)"

# Locate companion components if available
WEBD_BIN=""
if [ -f "web/server/diskos-webd" ]; then WEBD_BIN="web/server/diskos-webd"
elif [ -f "payload/diskos-webd" ]; then WEBD_BIN="payload/diskos-webd"
fi

WEBSH_BIN=""
if [ -f "payload/diskos-web.sh" ]; then WEBSH_BIN="payload/diskos-web.sh"
elif [ -f "web/diskos-web.sh" ]; then WEBSH_BIN="web/diskos-web.sh"
fi

WEB_DIR=""
if [ -d "web" ] && [ -f "web/index.html" ]; then WEB_DIR="web"; fi

BLUEALSA_BIN=""
if [ -f "payload/bluealsa" ]; then BLUEALSA_BIN="payload/bluealsa"; fi

BLUEALSA_CUSTOM_BIN=""
if [ -f "payload/bluealsa-custom" ]; then BLUEALSA_CUSTOM_BIN="payload/bluealsa-custom"; fi

BLUEALSA_CLI_BIN=""
if [ -f "payload/bluealsa-cli" ]; then BLUEALSA_CLI_BIN="payload/bluealsa-cli"; fi

LIBAPTX_BIN=""
if [ -f "payload/libaptx.so" ]; then LIBAPTX_BIN="payload/libaptx.so"; fi

LIBAPTX_HD_BIN=""
if [ -f "payload/libaptxHD.so" ]; then LIBAPTX_HD_BIN="payload/libaptxHD.so"; fi

AVRCPD_BIN=""
if [ -f "payload/diskos-avrcpd" ]; then AVRCPD_BIN="payload/diskos-avrcpd"
elif [ -f "src/avrcp/diskos-avrcpd" ]; then AVRCPD_BIN="src/avrcp/diskos-avrcpd"
fi

stream_with_progress() {
  local file="$1"
  local size="$2"
  if command -v pv >/dev/null 2>&1; then
    pv -N "   Upload" -p -t -e -r -b -s "$size" "$file"
    return
  fi
  if command -v python3 >/dev/null 2>&1; then
    python3 -c '
import sys, time
path = sys.argv[1]
size = int(sys.argv[2])
sent = 0
chunk = 65536
t0 = time.time()
with open(path, "rb") as f:
    while True:
        buf = f.read(chunk)
        if not buf:
            break
        sys.stdout.buffer.write(buf)
        sent += len(buf)
        now = time.time()
        elapsed = max(now - t0, 0.001)
        speed = sent / elapsed
        pct = (sent / size) * 100 if size else 100
        mb_sent = sent / 1048576
        mb_tot = size / 1048576
        bar_len = 25
        filled = int(bar_len * sent / size) if size else bar_len
        bar = "=" * filled + (">" if filled < bar_len else "=") + " " * max(0, bar_len - filled - 1)
        sys.stderr.write(f"\r   Upload: [{bar[:bar_len]}] {pct:5.1f}% {mb_sent:4.1f}/{mb_tot:4.1f}MB ({speed/1048576:.2f}MB/s)")
        sys.stderr.flush()
sys.stderr.write("\n")
' "$file" "$size"
    return
  fi
  cat "$file"
}

run_remote() {
  local cmd="$1"
  if [ "$TRANSPORT" = "adb" ]; then
    if [ "${#cmd}" -ge 900 ]; then
      local tmp_sh
      tmp_sh="$(mktemp "/tmp/diskos-remote.XXXXXX.sh")"
      printf '%s\n' "$cmd" > "$tmp_sh"
      "${ADB[@]}" push "$tmp_sh" /tmp/.diskos-remote.sh >/dev/null
      rm -f "$tmp_sh"
      "${ADB[@]}" shell 'sh /tmp/.diskos-remote.sh; rc=$?; rm -f /tmp/.diskos-remote.sh; exit $rc' | tr -d '\r'
    else
      "${ADB[@]}" shell "$cmd" | tr -d '\r'
    fi
  else
    "${SSH[@]}" "root@$IP" "$cmd"
  fi
}

push_file() {
  local local_path="$1"
  local remote_path="$2"
  local size
  size="$(wc -c < "$local_path" | tr -d ' ')"
  if [ "$TRANSPORT" = "adb" ]; then
    "${ADB[@]}" push "$local_path" "$remote_path"
  else
    stream_with_progress "$local_path" "$size" | "${SSH[@]}" "root@$IP" "cat > '$remote_path'"
  fi
}

push_tar() {
  local local_dir="$1"
  local remote_dir="$2"
  shift 2
  if [ "$TRANSPORT" = "adb" ]; then
    local tmp_tar
    tmp_tar="$(mktemp "/tmp/diskos-web.XXXXXX.tar")"
    tar -c -C "$local_dir" "$@" -f "$tmp_tar"
    "${ADB[@]}" push "$tmp_tar" /tmp/diskos-web.tar
    rm -f "$tmp_tar"
    run_remote "tar -xf /tmp/diskos-web.tar -C '$remote_dir' && rm -f /tmp/diskos-web.tar"
  else
    tar -c -C "$local_dir" "$@" | "${SSH[@]}" "root@$IP" "tar -x -C '$remote_dir'"
  fi
}

echo ">> Transport:   $TRANSPORT"
echo ">> Target:      $TARGET_DESC"
echo ">> Binary:      $BIN (${BIN_SIZE_MB} MB, md5: $MD5)"
if [ -n "$WEBD_BIN" ]; then echo ">> Web daemon:  $WEBD_BIN"; fi
if [ -n "$WEBSH_BIN" ]; then echo ">> Web script:  $WEBSH_BIN"; fi
if [ -n "$WEB_DIR" ]; then echo ">> Web assets:  $WEB_DIR/"; fi
if [ -n "$BLUEALSA_BIN" ]; then echo ">> BlueALSA:    $BLUEALSA_BIN"; fi
if [ -n "$BLUEALSA_CUSTOM_BIN" ]; then echo ">> BlueALSA bin:$BLUEALSA_CUSTOM_BIN"; fi
if [ -n "$BLUEALSA_CLI_BIN" ]; then echo ">> BlueALSA CLI:$BLUEALSA_CLI_BIN"; fi
if [ -n "$LIBAPTX_BIN" ]; then echo ">> aptX shim:   $LIBAPTX_BIN"; fi
if [ -n "$LIBAPTX_HD_BIN" ]; then echo ">> aptX-HD shim:$LIBAPTX_HD_BIN"; fi
if [ -n "$AVRCPD_BIN" ]; then echo ">> AVRCP daemon:$AVRCPD_BIN"; fi

# Ensure destination directories exist on device
run_remote "mkdir -p /usr/data/bin /usr/data/web /usr/data/lib"

# 1. Stage mq_ui and verify exact md5 before touching live binary
echo ">> [1/4] Uploading UI binary to device (/usr/data/mq_ui.new)..."
push_file "$BIN" /usr/data/mq_ui.new
REMOTE_MD5="$(run_remote 'chmod 755 /usr/data/mq_ui.new && md5sum /usr/data/mq_ui.new | cut -d" " -f1' | tr -d '\r\n ')"

if [ "$REMOTE_MD5" != "$MD5" ]; then
  echo "ERROR: md5 mismatch (local=$MD5, remote=$REMOTE_MD5) - aborting, live binary untouched" >&2
  exit 1
fi
echo "   Integrity verified (remote md5 matches local: $REMOTE_MD5)"

# 2. Deploy Web UI daemon and script if present
if [ -n "$WEBD_BIN" ]; then
  echo ">> [2/4] Uploading diskos-webd daemon (/usr/data/bin/diskos-webd)..."
  push_file "$WEBD_BIN" /usr/data/bin/diskos-webd.new
  run_remote 'chmod 755 /usr/data/bin/diskos-webd.new && mv -f /usr/data/bin/diskos-webd.new /usr/data/bin/diskos-webd'
fi
if [ -n "$WEBSH_BIN" ]; then
  echo ">> [2/4] Uploading diskos-web.sh (/usr/data/bin/diskos-web.sh)..."
  push_file "$WEBSH_BIN" /usr/data/bin/diskos-web.sh.new
  run_remote 'chmod 755 /usr/data/bin/diskos-web.sh.new && mv -f /usr/data/bin/diskos-web.sh.new /usr/data/bin/diskos-web.sh'
fi

# 3. Deploy Web static assets if present
if [ -n "$WEB_DIR" ]; then
  echo ">> [3/4] Uploading Web UI assets (/usr/data/web/)..."
  push_tar "$WEB_DIR" /usr/data/web index.html style.css app.js
fi

# 3b. Deploy BlueALSA wrapper and binaries if present
if [ -n "$BLUEALSA_BIN" ]; then
  echo ">> [3b/4] Uploading BlueALSA wrapper (/usr/data/bluealsa)..."
  push_file "$BLUEALSA_BIN" /usr/data/bluealsa.new
  run_remote 'chmod 755 /usr/data/bluealsa.new && mv -f /usr/data/bluealsa.new /usr/data/bluealsa'
fi
if [ -n "$BLUEALSA_CUSTOM_BIN" ]; then
  echo ">> [3c/4] Uploading bluealsa-custom binary (/usr/data/bin/bluealsa-custom)..."
  push_file "$BLUEALSA_CUSTOM_BIN" /usr/data/bin/bluealsa-custom.new
  run_remote 'chmod 755 /usr/data/bin/bluealsa-custom.new && mv -f /usr/data/bin/bluealsa-custom.new /usr/data/bin/bluealsa-custom'
fi
if [ -n "$BLUEALSA_CLI_BIN" ]; then
  echo ">> [3c/4] Uploading bluealsa-cli wrapper (/usr/data/bluealsa-cli)..."
  push_file "$BLUEALSA_CLI_BIN" /usr/data/bluealsa-cli.new
  run_remote 'chmod 755 /usr/data/bluealsa-cli.new && mv -f /usr/data/bluealsa-cli.new /usr/data/bluealsa-cli'
fi
if [ -n "$LIBAPTX_BIN" ]; then
  echo ">> [3c/4] Uploading aptX shim (/usr/data/lib/libaptx.so)..."
  push_file "$LIBAPTX_BIN" /usr/data/lib/libaptx.so.new
  run_remote 'chmod 755 /usr/data/lib/libaptx.so.new && mv -f /usr/data/lib/libaptx.so.new /usr/data/lib/libaptx.so'
fi
if [ -n "$LIBAPTX_HD_BIN" ]; then
  echo ">> [3c/4] Uploading aptX-HD shim (/usr/data/lib/libaptxHD.so)..."
  push_file "$LIBAPTX_HD_BIN" /usr/data/lib/libaptxHD.so.new
  run_remote 'chmod 755 /usr/data/lib/libaptxHD.so.new && mv -f /usr/data/lib/libaptxHD.so.new /usr/data/lib/libaptxHD.so'
fi
if [ -n "$AVRCPD_BIN" ]; then
  echo ">> [3d/4] Uploading diskos-avrcpd daemon (/usr/data/diskos-avrcpd)..."
  run_remote 'killall -9 diskos-avrcpd 2>/dev/null || true'
  push_file "$AVRCPD_BIN" /usr/data/diskos-avrcpd.new
  run_remote 'chmod 755 /usr/data/diskos-avrcpd.new && mv -f /usr/data/diskos-avrcpd.new /usr/data/diskos-avrcpd'
fi

# 4. Swap in and hot-reload safely.
#    - On V2.73 (/usr/project/fiio_init.sh tracks exact $PID_UI): killing only mq_ui makes fiio_init
#      respawn /opt/diskos/mq_ui from read-only squashfs. Feed watchdog and stop mq_player so
#      fiio_init runs stop_fiio crash -> start_fiio and supervises the new /usr/data/mq_ui.
#    - On V2.57 and older: use the zero-gap setsid replacement so the pgrep-based watchdog stays idle.
echo ">> [4/4] Swapping in binary and hot-reloading UI & Web daemon..."
run_remote '
echo "   [1/5] Staging binary (/usr/data/mq_ui.new -> /usr/data/mq_ui)..."
mv -f /usr/data/mq_ui.new /usr/data/mq_ui || { echo "ERROR: could not swap in the new binary" >&2; exit 1; }
sync

if [ -f /usr/project/fiio_init.sh ]; then
  echo "   [2/5] V2.73 fiio_init.sh detected -> restarting via watchdog-safe mq_player bounce..."
  # When booted from an OTA slot (BUILD=trial|good|prev), fiio_init.sh runs diskos-launch
  # /usr/data/mq_ui, which checks /usr/data/mq_ui against the old OTA SHA-256 in /tmp/.diskos_run,
  # rejects this dev binary, and silently falls back to /opt/diskos/mq_ui. Clearing the volatile
  # tmpfs marker lets fiio_init.sh take its direct /usr/data/mq_ui branch for this session only
  # (reboot behavior is unaffected).
  rm -f /tmp/.diskos_run
  (cmd_watchdog feed 2>/dev/null || true)
  killall -9 diskos-avrcpd 2>/dev/null || true
  pl_old="$(pidof mq_player 2>/dev/null || true)"
  if [ -n "$pl_old" ]; then
    kill -TERM $pl_old 2>/dev/null || true
  else
    killall -TERM mq_ui 2>/dev/null || true
  fi
  echo "   [3/5] Waiting for supervised /usr/data/mq_ui and mq_player..."
  ok=0
  target_pid=""
  player_pid=""
  i=0
  while [ "$i" -lt 12 ]; do
    (cmd_watchdog feed 2>/dev/null || true)
    sleep 1
    target_pid=""
    for p in $(pidof mq_ui 2>/dev/null); do
      if [ "$(readlink /proc/$p/exe 2>/dev/null)" = /usr/data/mq_ui ]; then
        target_pid="$p"
        break
      fi
    done
    player_pid="$(pidof mq_player 2>/dev/null || true)"
    if [ -n "$target_pid" ] && [ -n "$player_pid" ]; then
      ok=1
      break
    fi
    i=$((i + 1))
    echo "         Waiting for UI + player... (${i}s/12s)"
  done
  if [ "$ok" != 1 ]; then
    echo "ERROR: /usr/data/mq_ui or mq_player did not come up after 12s" >&2
    exit 1
  fi
  (cmd_watchdog feed 2>/dev/null || true)
  sleep 1
  (cmd_watchdog feed 2>/dev/null || true)
  echo "         /usr/data/mq_ui is running (PID: $target_pid)"
else
  echo "   [2/5] Launching /usr/data/mq_ui and stopping previous mq_ui (zero-gap)..."
  old_ui="$(pidof mq_ui 2>/dev/null || true)"
  setsid /usr/data/mq_ui </dev/null >/usr/data/diskos_boot.log 2>&1 &
  [ -n "$old_ui" ] && kill -9 $old_ui 2>/dev/null || true
  killall -9 diskos-avrcpd 2>/dev/null || true

  echo "   [3/5] Waiting for /usr/data/mq_ui to initialize..."
  ok=0
  i=0
  target_pid=""
  while [ "$i" -lt 10 ]; do
    sleep 1
    for p in $(pidof mq_ui 2>/dev/null); do
      if [ "$(readlink /proc/$p/exe 2>/dev/null)" = /usr/data/mq_ui ]; then
        ok=1
        target_pid="$p"
        break
      fi
    done
    if [ "$ok" = 1 ]; then break; fi
    i=$((i + 1))
    echo "         Waiting for UI to come up... (${i}s/10s)"
  done
  if [ "$ok" != 1 ]; then
    echo "ERROR: /usr/data/mq_ui did not come up after 10s - NOT pruning; the watchdog will restore stock" >&2
    exit 1
  fi
  echo "         /usr/data/mq_ui is running (PID: $target_pid)"
fi

echo "   [4/5] Checking for competing stock/opt mq_ui instances..."
pruned=0
for p in $(pidof mq_ui 2>/dev/null); do
  exe="$(readlink /proc/$p/exe 2>/dev/null || true)"
  if [ "$exe" = /usr/bin/mq_ui ] || [ "$exe" = /opt/diskos/mq_ui ]; then
    kill -9 "$p" 2>/dev/null || true
    pruned=$((pruned + 1))
  fi
done
if [ "$pruned" -gt 0 ]; then
  echo "         Pruned $pruned competing instance(s)"
fi

echo "   [5/5] Restarting diskOS Web Server daemon & checking BlueALSA mount..."
if [ -x /usr/data/bin/diskos-web.sh ]; then
  /bin/sh /usr/data/bin/diskos-web.sh restart >/dev/null 2>&1 || true
fi
if [ -x /usr/data/bluealsa ] && [ -e /opt/diskos/bin/bluealsa ]; then
  grep -q " /opt/diskos/bin/bluealsa " /proc/mounts || mount -o bind /usr/data/bluealsa /opt/diskos/bin/bluealsa 2>/dev/null || true
fi
if [ -x /usr/data/bluealsa-cli ] && [ -e /opt/diskos/bin/bluealsa-cli ]; then
  grep -q " /opt/diskos/bin/bluealsa-cli " /proc/mounts || mount -o bind /usr/data/bluealsa-cli /opt/diskos/bin/bluealsa-cli 2>/dev/null || true
fi

player_pid="$(pidof mq_player 2>/dev/null || true)"
if [ -n "$player_pid" ]; then
  echo ">> Deployed successfully: /usr/data/mq_ui running (PID $target_pid); mq_player alive (PID $player_pid)"
else
  echo ">> Deployed: /usr/data/mq_ui running (PID $target_pid), but mq_player is NOT running (check the device)" >&2
fi
'
