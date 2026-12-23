#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Package diskOS Zero-Flash App Edition for stock FiiO Snowsky DISC V2.73+
# Output: build/dist/diskos-v273-app.zip
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
OUT_DIR="$ROOT/build/dist"
STAGE="$ROOT/build/app-stage"
ZIP="$OUT_DIR/diskos-v273-app.zip"

mkdir -p "$OUT_DIR"
rm -rf "$STAGE" "$ZIP"
mkdir -p "$STAGE/diskOS/bin" "$STAGE/diskOS/lib"

cp -f "$ROOT/app_pkg/app.json" "$STAGE/diskOS/app.json"
cp -f "$ROOT/app_pkg/diskos-app-run" "$STAGE/diskOS/diskos-app-run"
chmod 0755 "$STAGE/diskOS/diskos-app-run"
if [ -f "$ROOT/app_pkg/icon.png" ]; then
    cp -f "$ROOT/app_pkg/icon.png" "$STAGE/diskOS/icon.png"
    chmod 0644 "$STAGE/diskOS/icon.png"
fi

for f in mq_ui diskos-rmguard diskos-artdec bluealsa bluealsa-custom bluealsa-cli diskos-avrcpd diskos-webd; do
    if [ -f "$ROOT/payload/$f" ]; then
        cp -f "$ROOT/payload/$f" "$STAGE/diskOS/bin/$f"
        chmod 0755 "$STAGE/diskOS/bin/$f"
    fi
done

for f in libaptx.so libaptxHD.so; do
    if [ -f "$ROOT/payload/$f" ]; then
        cp -f "$ROOT/payload/$f" "$STAGE/diskOS/lib/$f"
        chmod 0755 "$STAGE/diskOS/lib/$f"
    fi
done

if [ -f "$ROOT/payload/diskos-web-assets.tar.gz" ]; then
    cp -f "$ROOT/payload/diskos-web-assets.tar.gz" "$STAGE/diskOS/bin/diskos-web-assets.tar.gz"
    chmod 0644 "$STAGE/diskOS/bin/diskos-web-assets.tar.gz"
fi

python3 - "$STAGE" "$ZIP" << 'PY'
import os, sys, zipfile
stage, out_zip = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out_zip, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
    for root, dirs, files in sorted(os.walk(stage)):
        dirs.sort()
        for name in sorted(files):
            full = os.path.join(root, name)
            arc = os.path.relpath(full, stage).replace(os.sep, '/')
            st = os.stat(full)
            zi = zipfile.ZipInfo(arc, (2026, 12, 20, 0, 0, 0))
            zi.external_attr = (st.st_mode & 0xFFFF) << 16
            zi.compress_type = zipfile.ZIP_DEFLATED
            with open(full, 'rb') as f:
                zf.writestr(zi, f.read())
PY

rm -rf "$STAGE"
echo "Built $ZIP ($(wc -c < "$ZIP") bytes)"
