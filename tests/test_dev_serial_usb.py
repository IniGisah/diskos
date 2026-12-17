# SPDX-License-Identifier: MIT
# Copyright (C) 2026 diskOS contributors
"""Tests for on-demand dev USB serial gadget lifecycle and USB mode coexistence."""

import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
S99 = ROOT / "payload" / "S99usbserial"
DEBUG_SH = ROOT / "payload" / "diskos-debug.sh"
MAIN_C = ROOT / "ui" / "main.c"
DEBUG_UI_C = ROOT / "ui" / "debug_ui.c"


class TestDevSerialUsbCoexistence(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.TemporaryDirectory()
        self.root = Path(self.td.name)
        self.configfs = self.root / "config"
        self.udc_dir = self.root / "udc"
        self.udc_dir.mkdir(parents=True)
        (self.udc_dir / "13500000.otg_new").write_text("")
        self.tty_dev = self.root / "ttyGS0"
        self.flag = self.root / "serial_enable"
        self.suppid = self.root / "serial_sup.pid"
        self.log = self.root / "usbserial.log"
        self.dbg_self = self.root / "sshd"
        self.dbg_self.mkdir(parents=True)

    def tearDown(self):
        self.td.cleanup()

    def _env(self, no_supervisor=True):
        env = os.environ.copy()
        env["DISKOS_CONFIGFS"] = str(self.configfs)
        env["DISKOS_UDC_DIR"] = str(self.udc_dir)
        env["DISKOS_TTY_DEV"] = str(self.tty_dev)
        env["DISKOS_SERIAL_FLAG"] = str(self.flag)
        env["DISKOS_SERIAL_SUPPID"] = str(self.suppid)
        env["DISKOS_SERIAL_LOG"] = str(self.log)
        env["DISKOS_DEBUG_SELF"] = str(self.dbg_self)
        env["DISKOS_SERIAL_HELPER"] = str(S99)
        if no_supervisor:
            env["DISKOS_NO_SUPERVISOR"] = "1"
        return env

    def _run_s99(self, *args):
        return subprocess.run(
            ["sh", str(S99), *args],
            env=self._env(),
            capture_output=True,
            text=True,
        )

    def test_boot_start_leaves_configfs_and_udc_free(self):
        self.flag.write_text("")
        self.suppid.write_text("99999")
        res = self._run_s99("start")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertFalse((self.configfs / "usb_gadget" / "serial_demo").exists())
        self.assertFalse(self.flag.exists())
        self.assertFalse(self.suppid.exists())

    def test_gadget_on_and_off_lifecycle(self):
        self.tty_dev.write_text("")  # pre-create so wait loop returns immediately
        on_res = self._run_s99("gadget-on")
        self.assertEqual(on_res.returncode, 0, on_res.stderr)

        g = self.configfs / "usb_gadget" / "serial_demo"
        self.assertTrue(g.is_dir())
        self.assertTrue((g / "configs" / "c.1" / "acm.0").exists())
        self.assertEqual((g / "UDC").read_text().strip(), "13500000.otg_new")
        self.assertTrue(self.flag.exists())

        off_res = self._run_s99("gadget-off")
        self.assertEqual(off_res.returncode, 0, off_res.stderr)
        self.assertFalse(g.exists())
        self.assertFalse(self.flag.exists())

    def test_gadget_on_refuses_when_usb_dac_or_storage_active(self):
        for other in ("uac_demo", "storage_demo"):
            with self.subTest(other=other):
                other_dir = self.configfs / "usb_gadget" / other
                other_dir.mkdir(parents=True, exist_ok=True)
                res = self._run_s99("gadget-on")
                self.assertNotEqual(res.returncode, 0)
                self.assertFalse((self.configfs / "usb_gadget" / "serial_demo").exists())
                other_dir.rmdir()

    def test_debug_script_delegates_to_serial_helper_and_fails_closed_public(self):
        # Mock helper logs calls and creates nothing (no real ttyGS0 char dev) -> fails closed
        mock_helper = self.root / "mock_s99.sh"
        calls = self.root / "calls.log"
        mock_helper.write_text(f"#!/bin/sh\necho \"$1\" >> {calls}\nexit 0\n")
        mock_helper.chmod(0o755)

        env = self._env()
        env["DISKOS_SERIAL_HELPER"] = str(mock_helper)

        on_res = subprocess.run(["sh", str(DEBUG_SH), "serial-on"], env=env, capture_output=True, text=True)
        self.assertEqual(on_res.returncode, 1)
        self.assertIn("no ttyGS0", on_res.stdout)
        self.assertIn("gadget-on", calls.read_text())

        off_res = subprocess.run(["sh", str(DEBUG_SH), "serial-off"], env=env, capture_output=True, text=True)
        self.assertEqual(off_res.returncode, 0)
        self.assertIn("off", off_res.stdout)
        self.assertIn("gadget-off", calls.read_text())

        # Public build (no S99usbserial) -> serial-on fails closed without spawning gadget
        env["DISKOS_SERIAL_HELPER"] = str(self.root / "nonexistent")
        pub_res = subprocess.run(["sh", str(DEBUG_SH), "serial-on"], env=env, capture_output=True, text=True)
        self.assertEqual(pub_res.returncode, 1)
        self.assertIn("no ttyGS0", pub_res.stdout)

    def test_main_and_debug_ui_suspend_serial_for_usb_modes(self):
        main_txt = MAIN_C.read_text()
        self.assertGreaterEqual(main_txt.count("debug_serial_suspend_for_usb();"), 3)
        for mode_block in ("if(mode == 4){", "case 1:", "case 3:"):
            pos = main_txt.index(mode_block)
            snippet = main_txt[pos:pos + 220]
            self.assertIn("debug_serial_suspend_for_usb();", snippet, f"missing in {mode_block}")

        dbg_txt = DEBUG_UI_C.read_text()
        self.assertIn("void debug_serial_suspend_for_usb(void)", dbg_txt)
        self.assertIn("serial_running()", dbg_txt)


if __name__ == "__main__":
    unittest.main()
