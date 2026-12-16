# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 diskOS contributors
"""Verify the pinned zlib source used by the static SquashFS build."""
import hashlib
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build' / 'build-squashfs-static.sh'
SOURCE = ROOT / 'corresponding-source' / 'linux-squashfs-musl'


class SquashFSBuildPins(unittest.TestCase):
    def test_zlib_download_matches_corresponding_source_archive(self):
        script = BUILD.read_text()
        self.assertIn('corresponding-source/linux-squashfs-musl', script)
        self.assertIn(
            'fetch zlib-1.3.2.tar.gz https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz "$ZLIB_SHA256"',
            script)
        pin = re.search(r'^ZLIB_SHA256=([0-9a-f]{64})$', script, re.MULTILINE)
        self.assertIsNotNone(pin)
        archive = SOURCE / 'zlib-1.3.2.tar.gz'
        self.assertEqual(hashlib.sha256(archive.read_bytes()).hexdigest(), pin.group(1))


if __name__ == '__main__':
    unittest.main()
