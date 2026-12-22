#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 diskOS contributors
# diskos-touch.sh - drive the device touchscreen over ADB or SSH (tap / swipe), for automated navigation.
#
# Coordinates are SCREEN coordinates (0..359, origin top-left) matching an upright screenshot from
# diskos-shot.sh, so the loop is: capture a screenshot, read the pixel you want, tap it. The on-device
# injector (tinj) applies the 180-degree panel rotation for you.
#
# Usage:
#   ./tools/diskos-touch.sh [--adb|--ssh] tap   <x> <y>
#   ./tools/diskos-touch.sh [--adb|--ssh] swipe <x1> <y1> <x2> <y2>
#   DISKOS_ADB=1 ./tools/diskos-touch.sh tap <x> <y>
#   DISKOS_IP=<ip> DISKOS_PW=<debug-password> ./tools/diskos-touch.sh tap <x> <y>
#
# Requires tinj on the device at /usr/data/tinj. Build it once from tinj.c and push it (see README).
# Requires: adb (for ADB) or sshpass + ssh (for SSH).
set -euo pipefail

TRANSPORT="${DISKOS_TRANSPORT:-}"
if [ "${DISKOS_ADB:-0}" = "1" ]; then TRANSPORT="adb"; fi

usage() { echo "usage: $0 [--adb|--ssh] tap <x> <y> | swipe <x1> <y1> <x2> <y2>" >&2; exit 2; }

while [ $# -gt 0 ]; do
  case "$1" in
    --adb|-a) TRANSPORT="adb"; shift ;;
    --ssh)    TRANSPORT="ssh"; shift ;;
    *)        break ;;
  esac
done

# validate the command + argument count, and that every coordinate is a plain integer.
# This is passed into a remote root shell, so nothing but the fixed keyword and integers may go through.
CMD="${1:-}"; shift || true
case "$CMD" in
  tap)   [ "$#" -eq 2 ] || usage ;;
  swipe) [ "$#" -eq 4 ] || usage ;;
  *)     usage ;;
esac
for a in "$@"; do
  case "$a" in ''|*[!0-9]*) echo "coordinates must be non-negative integers (0..359)" >&2; exit 2 ;; esac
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

run_remote() {
  local cmd="$1"
  if [ "$TRANSPORT" = "adb" ]; then
    "${ADB[@]}" shell "$cmd" | tr -d '\r'
  else
    "${SSH[@]}" "root@$IP" "$cmd"
  fi
}

if [ "$TRANSPORT" = "adb" ]; then
  command -v adb >/dev/null 2>&1 || { echo "ERROR: adb not found" >&2; exit 1; }
  state="$("${ADB[@]}" get-state 2>/dev/null || true)"
  [ "$state" = "device" ] || { echo "ERROR: no ADB device connected (adb get-state: ${state:-none})" >&2; exit 1; }
  TARGET_DESC="ADB"
else
  IP="${DISKOS_IP:?set DISKOS_IP to the device IP (shown in Debug Mode)}"
  export SSHPASS="${DISKOS_PW:?set DISKOS_PW to the Debug Mode SSH password}"
  SSH=(sshpass -e ssh -o StrictHostKeyChecking=accept-new -o ConnectTimeout=8 -o LogLevel=ERROR)
  TARGET_DESC="root@$IP"
fi

if ! run_remote 'test -x /usr/data/tinj'; then
  echo "tinj not found on device (/usr/data/tinj). Build it once and push it:" >&2
  echo "  \${CROSS}gcc -O2 -static -o tinj tools/tinj.c" >&2
  echo "  adb push tinj /usr/data/tinj && adb shell chmod 755 /usr/data/tinj" >&2
  echo "  # or via SSH:" >&2
  echo "  sshpass -e scp tinj root@\"\$DISKOS_IP\":/usr/data/tinj && sshpass -e ssh root@\"\$DISKOS_IP\" chmod 755 /usr/data/tinj" >&2
  exit 1
fi

if [ "$CMD" = "tap" ]; then
  echo ">> Tapping at ($1, $2) on $TARGET_DESC..."
elif [ "$CMD" = "swipe" ]; then
  echo ">> Swiping from ($1, $2) to ($3, $4) on $TARGET_DESC..."
fi

# CMD is one of tap/swipe and every remaining arg is digits-only, so this is safe to interpolate.
run_remote "/usr/data/tinj $CMD $*"
echo ">> Touch event injected successfully"
