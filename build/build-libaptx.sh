#!/bin/sh
# SPDX-License-Identifier: LGPL-2.1-or-later
# Build standalone libfreeaptx-backed drop-in replacements for libaptx.so and libaptxHD.so.
# Stock FiiO /usr/lib/libaptx*.so wrap libavcodec.so.58, which is built without aptx/aptx_hd decoders.
#
# Usage:
#   FREEAPTX_SRC=/path/to/libfreeaptx build/build-libaptx.sh
#
# Upstream source: libfreeaptx (https://github.com/iamthehorker/libfreeaptx) - LGPL-2.1-or-later.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT="$HERE/.."
CROSS=${CROSS:-/home/luii/.local/toolchains/mips-ingenic-gcc720/mips-linux-gnu-ingenic-gcc7.2.0-glibc2.29-fp64-r5.1.0/bin/mips-linux-gnu-}
FREEAPTX_SRC=${FREEAPTX_SRC:-}

if [ -z "$FREEAPTX_SRC" ] || [ ! -f "$FREEAPTX_SRC/freeaptx.c" ]; then
    echo "Usage: FREEAPTX_SRC=/path/to/libfreeaptx $0" >&2
    exit 1
fi

SHIM="$ROOT/src/aptx-shim/aptx_shim.c"
CFLAGS="-EL -mips32r2 -mnan=2008 -mfp64 -O2 -fPIC -shared -Wall -Wextra"

"${CROSS}gcc" $CFLAGS -Wl,-soname,libaptx.so -I"$FREEAPTX_SRC" \
    "$FREEAPTX_SRC/freeaptx.c" "$SHIM" -o "$ROOT/payload/libaptx.so"
"${CROSS}gcc" $CFLAGS -DAPTX_HD -Wl,-soname,libaptxHD.so -I"$FREEAPTX_SRC" \
    "$FREEAPTX_SRC/freeaptx.c" "$SHIM" -o "$ROOT/payload/libaptxHD.so"
"${CROSS}strip" "$ROOT/payload/libaptx.so" "$ROOT/payload/libaptxHD.so"
chmod 0755 "$ROOT/payload/libaptx.so" "$ROOT/payload/libaptxHD.so"

echo "Built payload/libaptx.so and payload/libaptxHD.so"
