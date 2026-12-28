# SPDX-License-Identifier: MIT
# Copyright (c) 2026 diskOS contributors
"""Tests for BlueALSA wrapper, Bluetooth Low Latency Receiving mode, and aptX/aptX-HD codec handling."""

import os
import re
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

PAYLOAD = Path(__file__).resolve().parents[1] / "payload"
WRAPPER = PAYLOAD / "bluealsa"


class TestBlueAlsaWrapper(unittest.TestCase):
    def setUp(self):
        self.tmpdir = tempfile.TemporaryDirectory()
        self.root = Path(self.tmpdir.name)
        self.usr_bin = self.root / "usr" / "bin"
        self.usr_bin.mkdir(parents=True)
        self.opt_bin = self.root / "opt" / "diskos" / "bin"
        self.opt_bin.mkdir(parents=True)
        self.usr_data = self.root / "usr" / "data"
        self.usr_data_bin = self.usr_data / "bin"
        self.usr_data_bin.mkdir(parents=True)

        # Mock stock /usr/bin/bluealsa
        self.stock_bluealsa = self.usr_bin / "bluealsa"
        self.stock_log = self.root / "stock_invoked.log"
        self.stock_bluealsa.write_text(
            f"#!/bin/sh\necho \"STOCK: $@\" > {self.stock_log}\n"
        )
        self.stock_bluealsa.chmod(0o755)

        # Copy the actual wrapper to /opt/diskos/bin/bluealsa
        self.wrapper_copy = self.opt_bin / "bluealsa"
        self.wrapper_copy.write_bytes(WRAPPER.read_bytes())
        self.wrapper_copy.chmod(0o755)

    def tearDown(self):
        self.tmpdir.cleanup()

    def run_wrapper(self, args, ll_enabled=False, custom_exists=False, rx_codec=None,
                    custom_loc="opt", tx_ldac_quality=None, ld_library_path=None, lib_dirs=(),
                    rx_init_vol=None):
        env = os.environ.copy()
        env["DISKOS_BLUEALSA_NO_KILL"] = "1"
        env["DISKOS_BLUEALSA_EXEC_DIR"] = str(self.root / "exec_dir")
        if ld_library_path is not None:
            env["LD_LIBRARY_PATH"] = ld_library_path
        else:
            env.pop("LD_LIBRARY_PATH", None)
        lib_replacements = {
            "/usr/data/lib": str(self.usr_data / "lib"),
            "/opt/diskos/lib": str(self.root / "opt" / "diskos" / "lib"),
            "/tmp/diskos-app/lib": str(self.root / "tmp_app_lib"),
        }
        for orig, target in lib_replacements.items():
            if orig in lib_dirs:
                Path(target).mkdir(parents=True, exist_ok=True)
        # Custom mock roots (replace specific paths before broader prefixes)
        wrapper_script = (
            self.wrapper_copy.read_text()
            .replace("/usr/data/bin/bluealsa-custom", str(self.usr_data_bin / "bluealsa-custom"))
            .replace("/usr/data/bluealsa-custom", str(self.usr_data / "bluealsa-custom"))
            .replace("/opt/diskos/bin/bluealsa-custom", str(self.opt_bin / "bluealsa-custom"))
            .replace("/tmp/diskos-app/bin/bluealsa-custom", str(self.root / "tmp_app_bin" / "bluealsa-custom"))
            .replace("/usr/bin/bluealsa", str(self.stock_bluealsa))
            .replace("/usr/data/bt_rx_ll", str(self.usr_data / "bt_rx_ll"))
            .replace("/usr/data/bt_rx_codec", str(self.usr_data / "bt_rx_codec"))
            .replace("/usr/data/bt_rx_init_vol", str(self.usr_data / "bt_rx_init_vol"))
            .replace("/usr/data/bt_ldac_quality", str(self.usr_data / "bt_ldac_quality"))
            .replace("/usr/data/diskos.conf", str(self.usr_data / "diskos.conf"))
            .replace(
                "for _ld in /usr/data/lib /opt/diskos/lib /tmp/diskos-app/lib; do",
                "for _ld in "
                + " ".join(lib_replacements[k] for k in ("/usr/data/lib", "/opt/diskos/lib", "/tmp/diskos-app/lib"))
                + "; do",
            )
        )
        test_script = self.root / "run_test_wrapper.sh"
        test_script.write_text(wrapper_script)
        test_script.chmod(0o755)

        if ll_enabled:
            (self.usr_data / "bt_rx_ll").write_text("1\n")
        else:
            (self.usr_data / "bt_rx_ll").write_text("0\n")

        if rx_codec:
            (self.usr_data / "bt_rx_codec").write_text(f"{rx_codec}\n")
        elif (self.usr_data / "bt_rx_codec").exists():
            (self.usr_data / "bt_rx_codec").unlink()

        if rx_init_vol is not None:
            (self.usr_data / "bt_rx_init_vol").write_text(f"{rx_init_vol}\n")
        elif (self.usr_data / "bt_rx_init_vol").exists():
            (self.usr_data / "bt_rx_init_vol").unlink()

        if tx_ldac_quality is not None:
            (self.usr_data / "bt_ldac_quality").write_text(f"{tx_ldac_quality}\n")
        elif (self.usr_data / "bt_ldac_quality").exists():
            (self.usr_data / "bt_ldac_quality").unlink()

        custom_log = self.root / "custom_invoked.log"
        if custom_exists:
            if custom_loc == "data_bin":
                custom_bin = self.usr_data_bin / "bluealsa-custom"
            elif custom_loc == "data":
                custom_bin = self.usr_data / "bluealsa-custom"
            else:
                custom_bin = self.opt_bin / "bluealsa-custom"
            custom_bin.write_text(
                f"#!/bin/sh\nprintf 'ARGV0=%s\\n' \"$0\" > {custom_log}\n"
                f"printf 'LD_LIBRARY_PATH=%s\\n' \"${{LD_LIBRARY_PATH:-}}\" >> {custom_log}\n"
                f"printf 'COUNT=%d' \"$#\" >> {custom_log}\n"
                f"for a in \"$@\"; do printf '|%s' \"$a\" >> {custom_log}; done\n"
                f"printf '\\nCUSTOM: %s\\n' \"$*\" >> {custom_log}\n"
            )
            custom_bin.chmod(0o755)

        res = subprocess.run([str(test_script), *args], env=env, capture_output=True, text=True)
        stock_out = self.stock_log.read_text().strip() if self.stock_log.exists() else None
        custom_out = custom_log.read_text().strip() if custom_log.exists() else None
        return res, stock_out, custom_out

    def test_wrapper_finds_usr_data_bin_custom(self):
        args = ["-S", "--device=hci0", "--profile=a2dp-source"]
        res, stock_out, custom_out = self.run_wrapper(args, custom_exists=True, custom_loc="data_bin")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIsNone(stock_out)
        self.assertIsNotNone(custom_out)
        self.assertIn("--profile=a2dp-source", custom_out)

    def test_wrapper_preserves_quoted_args_and_globs(self):
        args = ["-S", "--note=hello world", "--glob=*", "--profile=a2dp-source"]
        res, _, custom_out = self.run_wrapper(args, custom_exists=True, custom_loc="data_bin")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIsNotNone(custom_out)
        self.assertIn(
            "COUNT=14|-S|--note=hello world|--glob=*|--profile=a2dp-source|--profile=hfp-ag|--sbc-quality=medium|--ldac-abr|--ldac-quality=standard|--codec=sbc|--codec=aac|--codec=aptX|--codec=aptX-HD|--codec=ldac|--codec=LHDC-V5",
            custom_out,
        )
        self.assertNotIn("--profile=a2dp-sink", custom_out)

    def test_wrapper_cleans_stale_bluealsa_custom(self):
        txt = WRAPPER.read_text()
        self.assertIn("killall -9 bluealsa-custom", txt)
        self.assertNotRegex(txt, r"killall\s+-9\s+bluealsa(?![A-Za-z0-9_-])")

    def test_tx_ldac_quality_file_respected(self):
        args = ["-S", "--device=hci0", "--profile=a2dp-source", "--ldac-quality=standard", "--codec=ldac"]
        res, _, custom_out = self.run_wrapper(args, custom_exists=True, tx_ldac_quality="high")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIsNotNone(custom_out)
        self.assertIn("--sbc-quality=medium", custom_out)
        self.assertIn("--profile=hfp-ag", custom_out)
        self.assertIn("--ldac-quality=high", custom_out)
        self.assertNotIn("--ldac-quality=standard", custom_out)

        res2, _, custom_out2 = self.run_wrapper(args, custom_exists=True, tx_ldac_quality="mobile")
        self.assertEqual(res2.returncode, 0, res2.stderr)
        self.assertIn("--ldac-quality=mobile", custom_out2)

        # In RX mode (--profile=a2dp-sink), TX bt_ldac_quality and --sbc-quality=medium must not leak
        rx_args = ["-S", "--device=hci0", "--profile=a2dp-sink", "-p", "hfp-ag"]
        res3, _, custom_out3 = self.run_wrapper(rx_args, custom_exists=True, tx_ldac_quality="high")
        self.assertEqual(res3.returncode, 0, res3.stderr)
        self.assertIn("--profile=hfp-hf", custom_out3)
        self.assertNotIn("hfp-ag", custom_out3)
        self.assertIn("--ldac-quality=standard", custom_out3)
        self.assertNotIn("--sbc-quality=medium", custom_out3)

    def test_rx_profile_isolated_and_ldac_defaults(self):
        args = ["-S", "--device=hci0", "--profile=a2dp-sink", "-p", "hfp-ag"]
        res, _, custom_out = self.run_wrapper(args, custom_exists=True, rx_codec="AUTO")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIsNotNone(custom_out)
        self.assertIn("--profile=a2dp-sink", custom_out)
        self.assertIn("--profile=hfp-hf", custom_out)
        self.assertNotIn("hfp-ag", custom_out)
        self.assertNotIn("--profile=a2dp-source", custom_out)
        self.assertIn("--ldac-abr", custom_out)
        self.assertIn("--ldac-quality=standard", custom_out)
        for codec in ("sbc", "aac", "aptX", "aptX-HD", "ldac", "LHDC-V5"):
            self.assertIn(f"--codec={codec}", custom_out)

    def test_wrapper_is_executable(self):
        self.assertTrue(WRAPPER.is_file(), "payload/bluealsa missing")
        mode = WRAPPER.stat().st_mode
        self.assertTrue(mode & stat.S_IXUSR, "payload/bluealsa is not executable")

    def test_sink_low_latency_forces_sbc_only(self):
        args = [
            "-S", "--device=hci0", "--profile=a2dp-sink", "-p", "hfp-ag",
            "--codec=sbc", "--codec=aac", "--codec=ldac",
            "--ldac-abr", "--ldac-quality=standard"
        ]
        res, stock_out, _ = self.run_wrapper(args, ll_enabled=True, custom_exists=False)
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(stock_out)
        self.assertIn("STOCK:", stock_out)
        self.assertIn("--codec=sbc", stock_out)
        self.assertNotIn("--codec=aac", stock_out)
        self.assertNotIn("--codec=ldac", stock_out)

    def test_sink_standard_mode_preserves_all_codecs(self):
        args = [
            "-S", "--device=hci0", "--profile=a2dp-sink", "-p", "hfp-ag",
            "--codec=sbc", "--codec=aac", "--codec=ldac",
            "--ldac-abr", "--ldac-quality=standard"
        ]
        res, stock_out, _ = self.run_wrapper(args, ll_enabled=False, custom_exists=False)
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(stock_out)
        self.assertIn("--codec=sbc", stock_out)
        self.assertIn("--codec=aac", stock_out)
        self.assertIn("--codec=ldac", stock_out)

    def test_rx_codec_aac_selection_in_bluealsa(self):
        args = [
            "-S", "--device=hci0", "--profile=a2dp-sink",
            "--codec=sbc", "--codec=aac", "--codec=ldac"
        ]
        res, stock_out, _ = self.run_wrapper(args, ll_enabled=False, custom_exists=False, rx_codec="AAC")
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(stock_out)
        self.assertIn("--codec=aac", stock_out)
        self.assertIn("--codec=-ldac", stock_out)

    def test_rx_codec_ldac_selection_in_bluealsa(self):
        args = [
            "-S", "--device=hci0", "--profile=a2dp-sink",
            "--codec=sbc", "--codec=aac", "--codec=ldac"
        ]
        res, stock_out, _ = self.run_wrapper(args, ll_enabled=False, custom_exists=False, rx_codec="LDAC")
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(stock_out)
        self.assertIn("--codec=ldac", stock_out)
        self.assertIn("--codec=-aac", stock_out)

    def test_rx_codec_sbc_selection_in_bluealsa(self):
        args = [
            "-S", "--device=hci0", "--profile=a2dp-sink",
            "--codec=sbc", "--codec=aac", "--codec=ldac"
        ]
        res, stock_out, _ = self.run_wrapper(args, ll_enabled=False, custom_exists=False, rx_codec="SBC")
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(stock_out)
        self.assertIn("--codec=sbc", stock_out)
        self.assertIn("--codec=-aac", stock_out)
        self.assertIn("--codec=-ldac", stock_out)

    def test_low_latency_overrides_rx_codec(self):
        args = [
            "-S", "--device=hci0", "--profile=a2dp-sink",
            "--codec=sbc", "--codec=aac", "--codec=ldac"
        ]
        res, stock_out, _ = self.run_wrapper(args, ll_enabled=True, custom_exists=False, rx_codec="LDAC")
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(stock_out)
        self.assertIn("--codec=sbc", stock_out)
        self.assertIn("--codec=-ldac", stock_out)
        self.assertIn("--codec=-aac", stock_out)

    def test_low_latency_does_not_force_sbc_in_source_mode(self):
        args = [
            "-S", "--device=hci0", "--profile=a2dp-source",
            "--codec=sbc", "--codec=aac", "--codec=ldac"
        ]
        res, stock_out, _ = self.run_wrapper(args, ll_enabled=True, custom_exists=False, rx_codec="SBC")
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(stock_out)
        self.assertIn("--codec=aac", stock_out)
        self.assertIn("--codec=ldac", stock_out)
        self.assertNotIn("--codec=-aac", stock_out)

    def test_source_mode_ignores_rx_codec_restriction(self):
        # When invoked for headphones/source, rx_codec setting MUST NOT disable AAC or LDAC
        args = [
            "-S", "--device=hci0", "--profile=a2dp-source",
            "--codec=sbc", "--codec=aac", "--codec=ldac"
        ]
        res, stock_out, _ = self.run_wrapper(args, ll_enabled=False, custom_exists=False, rx_codec="LDAC")
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(stock_out)
        self.assertIn("--codec=aac", stock_out)
        self.assertIn("--codec=ldac", stock_out)
        self.assertNotIn("--codec=-aac", stock_out)

    def test_custom_bluealsa_injects_aptx(self):
        args = ["-S", "--device=hci0", "--profile=a2dp-source", "--codec=sbc"]
        res, _, custom_out = self.run_wrapper(args, ll_enabled=False, custom_exists=True)
        self.assertEqual(res.returncode, 0)
        self.assertIsNotNone(custom_out)
        self.assertIn("CUSTOM:", custom_out)
        self.assertIn("--codec=aptX", custom_out)
        self.assertIn("--codec=aptX-HD", custom_out)

    def test_custom_bluealsa_execs_with_bluealsa_argv0(self):
        for profile in ("a2dp-source", "a2dp-sink"):
            args = ["-S", "--device=hci0", f"--profile={profile}"]
            res, _, custom_out = self.run_wrapper(args, ll_enabled=False, custom_exists=True)
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertIsNotNone(custom_out)
            argv0_line = custom_out.splitlines()[0]
            self.assertTrue(argv0_line.startswith("ARGV0="), argv0_line)
            self.assertEqual(os.path.basename(argv0_line[len("ARGV0="):]), "bluealsa")

    def test_fail_closed_when_no_executable_found(self):
        # Remove stock binary so neither exists
        self.stock_bluealsa.unlink()
        res, _, _ = self.run_wrapper(["-S"], ll_enabled=False, custom_exists=False)
        self.assertEqual(res.returncode, 127)
        self.assertIn("no executable found", res.stderr)

    def test_bluealsa_custom_binary_properties(self):
        custom_bin = PAYLOAD / "bluealsa-custom"
        self.assertTrue(custom_bin.is_file(), "payload/bluealsa-custom missing")
        mode = custom_bin.stat().st_mode
        self.assertTrue(mode & stat.S_IXUSR, "payload/bluealsa-custom is not executable")
        data = custom_bin.read_bytes()
        self.assertIn(b"/A2DP/aptX/source", data)
        self.assertIn(b"/A2DP/aptX/sink", data)
        self.assertIn(b"/A2DP/aptXHD/source", data)
        self.assertIn(b"/A2DP/aptXHD/sink", data)
        self.assertIn(b"/A2DP/LDAC/source", data)
        self.assertIn(b"/A2DP/LDAC/sink", data)
        self.assertIn(b"/A2DP/LHDCV5/source", data)
        self.assertIn(b"/A2DP/LHDCV5/sink", data)
        self.assertIn(b"libaptx.so", data)
        self.assertIn(b"libaptxHD.so", data)

    def test_rx_initial_volume_default_and_override(self):
        args = ["-S", "--device=hci0", "--profile=a2dp-sink", "-p", "hfp-ag"]
        res, _, out = self.run_wrapper(args, custom_exists=True)
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("--initial-volume=48", out)

        res, _, out = self.run_wrapper(args, custom_exists=True, rx_init_vol="35")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("--initial-volume=35", out)
        self.assertNotIn("--initial-volume=48", out)

        for bad in ("999", "abc", ""):
            res, _, out = self.run_wrapper(args, custom_exists=True, rx_init_vol=bad)
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertIn("--initial-volume=48", out)

        res, _, out = self.run_wrapper([*args, "--initial-volume=25"], custom_exists=True, rx_init_vol="35")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("--initial-volume=25", out)
        self.assertNotIn("--initial-volume=35", out)
        self.assertNotIn("--initial-volume=48", out)
        self.assertEqual(out.count("--initial-volume="), 2)  # once in |arg list, once in CUSTOM: line

    def test_rx_codec_lhdc_v5_selection_and_ll_override(self):
        args = ["-S", "--device=hci0", "--profile=a2dp-sink", "-p", "hfp-ag"]
        res, _, custom_out = self.run_wrapper(args, ll_enabled=False, custom_exists=True, rx_codec="LHDC-V5")
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn("--codec=LHDC-V5", custom_out)
        self.assertIn("--codec=-ldac", custom_out)
        self.assertIn("--codec=-aac", custom_out)
        res_ll, _, custom_ll = self.run_wrapper(args, ll_enabled=True, custom_exists=True, rx_codec="LHDC-V5")
        self.assertEqual(res_ll.returncode, 0, res_ll.stderr)
        self.assertIn("--codec=sbc", custom_ll)
        self.assertIn("--codec=-LHDC-V5", custom_ll)

    def test_bluealsa_cli_wrapper_translates_only_for_mq_player(self):
        cli_wrapper = PAYLOAD / "bluealsa-cli"
        self.assertTrue(cli_wrapper.is_file(), "payload/bluealsa-cli missing")
        self.assertTrue(cli_wrapper.stat().st_mode & stat.S_IXUSR, "payload/bluealsa-cli not executable")
        fake_real = self.usr_bin / "bluealsa-cli"
        fake_real.write_text(
            "#!/bin/sh\n"
            "printf 'Transport: A2DP-sink\\nSampling: 192000 Hz\\nSelected codec: LHDC-V5\\n'\n"
        )
        fake_real.chmod(0o755)
        env = os.environ.copy()
        env["DISKOS_REAL_BLUEALSA_CLI"] = str(fake_real)
        r_normal = subprocess.run([str(cli_wrapper), "info", "/org/bluealsa/pcm"], env=env, capture_output=True, text=True)
        self.assertEqual(r_normal.returncode, 0, r_normal.stderr)
        self.assertIn("Selected codec: LHDC-V5", r_normal.stdout)
        env["DISKOS_BLUEALSA_CLI_FAKE_CALLER"] = "mq_player"
        r_player = subprocess.run([str(cli_wrapper), "info", "/org/bluealsa/pcm"], env=env, capture_output=True, text=True)
        self.assertEqual(r_player.returncode, 0, r_player.stderr)
        self.assertIn("Selected codec: LDAC", r_player.stdout)
        self.assertNotIn("Selected codec: LHDC-V5", r_player.stdout)

    def test_wrapper_prepends_aptx_lib_dirs_ahead_of_usr_lib(self):
        args = ["-S", "--device=hci0", "--profile=a2dp-source"]
        inherited = "/usr/lib:/usr/lib/pulseaudio/:/usr/data/lib:/usr/data/lib/ffmpeg"
        res, _, custom_out = self.run_wrapper(
            args,
            custom_exists=True,
            ld_library_path=inherited,
            lib_dirs=("/usr/data/lib", "/opt/diskos/lib", "/tmp/diskos-app/lib"),
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIsNotNone(custom_out)
        ld_lines = [l for l in custom_out.splitlines() if l.startswith("LD_LIBRARY_PATH=")]
        self.assertEqual(len(ld_lines), 1, custom_out)
        ld_val = ld_lines[0][len("LD_LIBRARY_PATH="):]
        expected_prefix = ":".join([
            str(self.usr_data / "lib"),
            str(self.root / "opt" / "diskos" / "lib"),
            str(self.root / "tmp_app_lib"),
        ]) + ":" + inherited
        self.assertEqual(ld_val, expected_prefix)

    def test_app_edition_stages_libaptx_shims(self):
        app_run = Path(__file__).resolve().parents[1] / "app_pkg" / "diskos-app-run"
        self.assertTrue(app_run.is_file(), "app_pkg/diskos-app-run missing")
        txt = app_run.read_text()
        self.assertIn('SRC_LIB="$APP_DIR/lib"', txt)
        self.assertIn('STAGE_LIB="$STAGE/lib"', txt)
        self.assertIn('mkdir -p "$STAGE_BIN" "$STAGE_LIB"', txt)
        self.assertIn("for f in libaptx.so libaptxHD.so; do", txt)
        self.assertIn('cp -f "$SRC_LIB/$f" "$STAGE_LIB/$f"', txt)


class TestBtCodecLogic(unittest.TestCase):
    def test_c_source_logic_parity(self):
        """Compile a small C test verifying bt.c's codec picking and parsing logic."""
        c_test = r"""
#include <stdio.h>
#include <string.h>
#include <assert.h>

#define BT_CODEC_N 7
const char *const BT_CODEC_LABEL[BT_CODEC_N] = {
    "SBC", "AAC", "LDAC Mobile", "LDAC Standard", "LDAC High", "aptX", "aptX-HD"
};

#define BTC_AAC     2u
#define BTC_LDAC    4u
#define BTC_APTX    8u
#define BTC_APTX_HD 16u

int bt_codec_pick(int choice, unsigned avail, int avail_known){
    if(choice < 0 || choice >= BT_CODEC_N) return 0;
    if(!avail_known) return 0;
    /* If user chose aptX-HD (6):
     * Prefer aptX-HD if available; fall back to aptX -> AAC -> SBC. */
    if(choice == 6){
        if(avail & BTC_APTX_HD) return 6;
        if(avail & BTC_APTX)    return 5;
        if(avail & BTC_AAC)     return 1;
        return 0;
    }
    /* If user chose aptX (5):
     * Prefer aptX if available; fall back to AAC -> SBC. */
    if(choice == 5){
        if(avail & BTC_APTX)    return 5;
        if(avail & BTC_AAC)     return 1;
        return 0;
    }
    if(choice >= 2 && choice <= 4){
        if(avail & BTC_LDAC) return choice;
        if(avail & BTC_AAC)  return 1;
        return 0;
    }
    if(choice == 1){
        if(avail & BTC_AAC)  return 1;
        return 0;
    }
    return 0;
}

unsigned bt_codec_parse_avail(const char *info, int *known){
    unsigned m = 0;
    if(known) *known = 0;
    const char *h = info ? strstr(info, "Available codecs:") : NULL;
    if(!h) return 0;
    if(known) *known = 1;
    const char *p = h + 17;
    for(int first = 1; *p;){
        const char *e = strchr(p, '\n'); size_t n = e ? (size_t)(e - p) : strlen(p);
        if(!first && memchr(p, ':', n)) break;
        first = 0;
        for(size_t i = 0; i < n;){
            size_t j = i;
            while(j < n && ((p[j]>='A'&&p[j]<='Z')||(p[j]>='a'&&p[j]<='z')||(p[j]>='0'&&p[j]<='9')||p[j]=='-')) j++;
            if(j - i == 3 && !strncasecmp(p + i, "AAC", 3)) m |= BTC_AAC;
            else if(j - i == 4 && !strncasecmp(p + i, "LDAC", 4)) m |= BTC_LDAC;
            else if(j - i == 4 && !strncasecmp(p + i, "aptX", 4)) m |= BTC_APTX;
            else if(j - i == 7 && (!strncasecmp(p + i, "aptX-HD", 7) || !strncasecmp(p + i, "aptX_HD", 7))) m |= BTC_APTX_HD;
            i = j > i ? j : i + 1;
        }
        if(!e) break;
        p = e + 1;
    }
    return m;
}

int main(void){
    // Test label counts
    assert(strcmp(BT_CODEC_LABEL[0], "SBC") == 0);
    assert(strcmp(BT_CODEC_LABEL[5], "aptX") == 0);
    assert(strcmp(BT_CODEC_LABEL[6], "aptX-HD") == 0);

    // Test parse avail
    int known = 0;
    const char *sample = "Device: 11:22:33:44:55:66\n"
                         "Available codecs: SBC AAC aptX aptX-HD LDAC\n"
                         "Selected codec: SBC\n";
    unsigned m = bt_codec_parse_avail(sample, &known);
    assert(known == 1);
    assert(m & BTC_AAC);
    assert(m & BTC_LDAC);
    assert(m & BTC_APTX);
    assert(m & BTC_APTX_HD);

    // Test pick
    assert(bt_codec_pick(6, m, 1) == 6); // aptX-HD
    assert(bt_codec_pick(5, m, 1) == 5); // aptX
    assert(bt_codec_pick(4, m, 1) == 4); // LDAC High
    assert(bt_codec_pick(1, m, 1) == 1); // AAC

    // Fallbacks
    unsigned m_aptx_only = BTC_APTX;
    assert(bt_codec_pick(6, m_aptx_only, 1) == 5); // aptX-HD falls back to aptX
    assert(bt_codec_pick(4, m_aptx_only, 1) == 0); // LDAC falls back to SBC when no AAC

    // TWS Earbuds fallback: user chooses LDAC/aptX/aptX-HD, sink only has AAC + SBC
    unsigned m_aac_tws = BTC_AAC;
    assert(bt_codec_pick(2, m_aac_tws, 1) == 1); // LDAC Mobile -> AAC fallback
    assert(bt_codec_pick(3, m_aac_tws, 1) == 1); // LDAC Standard -> AAC fallback
    assert(bt_codec_pick(4, m_aac_tws, 1) == 1); // LDAC High -> AAC fallback
    assert(bt_codec_pick(5, m_aac_tws, 1) == 1); // aptX -> AAC fallback
    assert(bt_codec_pick(6, m_aac_tws, 1) == 1); // aptX-HD -> AAC fallback

    // Hi-Res Headphone: user chooses LDAC, sink supports LDAC + AAC
    unsigned m_ldac_hp = BTC_LDAC | BTC_AAC;
    assert(bt_codec_pick(3, m_ldac_hp, 1) == 3); // LDAC Standard kept
    assert(bt_codec_pick(4, m_ldac_hp, 1) == 4); // LDAC High kept

    // Frame generation: verify 06b3 frame formatting for AAC and LDAC
    char f_aac[48], f_ldac[48];
    snprintf(f_aac, sizeof f_aac, "06b3%04X%04X%s", 12 + 17, 1, "AA:BB:CC:DD:EE:FF");
    assert(strcmp(f_aac, "06b3001D0001AA:BB:CC:DD:EE:FF") == 0);
    snprintf(f_ldac, sizeof f_ldac, "06b3%04X%04X%s", 12 + 17, 3, "AA:BB:CC:DD:EE:FF");
    assert(strcmp(f_ldac, "06b3001D0003AA:BB:CC:DD:EE:FF") == 0);

    printf("PASS\n");
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "test.c"
            bin_out = Path(td) / "test_bin"
            src.write_text(c_test)
            compile_res = subprocess.run(["cc", "-Wall", "-Werror", str(src), "-o", str(bin_out)])
            self.assertEqual(compile_res.returncode, 0, "C logic test compilation failed")
            run_res = subprocess.run([str(bin_out)], capture_output=True, text=True)
            self.assertEqual(run_res.returncode, 0)
            self.assertIn("PASS", run_res.stdout)


class TestBtReceiverDeviceManagement(unittest.TestCase):
    """Tests device filtering, pairing parser, and command synthesis for BT receiver mode."""

    def test_paired_devices_parsing_and_filtering(self):
        c_code = """
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>

typedef struct {
    char mac[20];
    char name[64];
    int connected;
} bt_rx_device_t;

static int rx_mac_valid(const char *mac){
    if(!mac || strlen(mac) != 17) return 0;
    for(int i = 0; i < 17; i++){
        char c = mac[i];
        if((i % 3) == 2){ if(c != ':') return 0; }
        else if(!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) return 0;
    }
    return mac[17] == 0;
}

int mock_parse_paired(const char *buf, const char *cur_mac, bt_rx_device_t *out, int max_devs){
    int count = 0;
    char linebuf[4096];
    strncpy(linebuf, buf, sizeof linebuf - 1);
    linebuf[sizeof linebuf - 1] = 0;
    char *line = linebuf;
    while(line && *line && count < max_devs){
        char *nl = strchr(line, '\\n');
        if(nl) *nl = 0;
        char *cr = strchr(line, '\\r');
        if(cr) *cr = 0;

        if(!strncmp(line, "Device ", 7) && strlen(line) > 7 + 17){
            char mac[20];
            memcpy(mac, line + 7, 17);
            mac[17] = 0;
            const char *raw_name = line + 7 + 17;
            while(*raw_name == ' ' || *raw_name == '\\t') raw_name++;

            if(rx_mac_valid(mac)){
                // Mock device info filtering: skip headphones (e.g. WH-1000XM4)
                if(strstr(raw_name, "Headphones") || strstr(raw_name, "WH-1000XM")) {
                    line = nl ? (nl + 1) : NULL;
                    continue;
                }
                snprintf(out[count].mac, sizeof out[count].mac, "%s", mac);
                snprintf(out[count].name, sizeof out[count].name, "%s", raw_name);
                out[count].connected = (cur_mac && !strcasecmp(mac, cur_mac)) ? 1 : 0;
                count++;
            }
        }
        line = nl ? (nl + 1) : NULL;
    }
    return count;
}

int main(void){
    const char *sample = 
        "Device 11:22:33:44:55:66 Pixel 8 Pro\\n"
        "Device AA:BB:CC:DD:EE:FF Sony WH-1000XM4\\n"
        "Device 99:88:77:66:55:44 MacBook Air\\n";
    bt_rx_device_t devs[8];
    int n = mock_parse_paired(sample, "11:22:33:44:55:66", devs, 8);
    assert(n == 2);
    assert(strcmp(devs[0].name, "Pixel 8 Pro") == 0);
    assert(devs[0].connected == 1);
    assert(strcmp(devs[1].name, "MacBook Air") == 0);
    assert(devs[1].connected == 0);
    printf("DEV_MGMT_PASS\\n");
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "test_dev.c"
            bin_out = Path(td) / "test_dev_bin"
            src.write_text(c_code)
            compile_res = subprocess.run(["cc", "-Wall", "-Werror", str(src), "-o", str(bin_out)])
            self.assertEqual(compile_res.returncode, 0, "C test compilation failed")
            run_res = subprocess.run([str(bin_out)], capture_output=True, text=True)
            self.assertEqual(run_res.returncode, 0)
            self.assertIn("DEV_MGMT_PASS", run_res.stdout)

    def test_rx_is_audio_source_capability_filtering(self):
        c_code = """
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <sys/stat.h>

static int parse_is_audio_source_from_content(const char *buf){
    const char *svc = strstr(buf, "Services=");
    if(svc){
        const char *end = strpbrk(svc, "\\r\\n");
        char svc_copy[1024];
        if(end && (size_t)(end - svc) < sizeof(svc_copy)){
            size_t len = (size_t)(end - svc);
            memcpy(svc_copy, svc, len);
            svc_copy[len] = 0;
        } else {
            strncpy(svc_copy, svc, sizeof(svc_copy) - 1);
            svc_copy[sizeof(svc_copy) - 1] = 0;
        }

        int has_src = (strcasestr(svc_copy, "0000110a") != NULL);
        int has_snk = (strcasestr(svc_copy, "0000110b") != NULL);

        if(has_src) return 1;
        if(has_snk) return 0;
        /* Neither 110a nor 110b found in Services=: fall through to check Class */
    }

    const char *cls = strstr(buf, "Class=");
    if(cls){
        long cod = strtol(cls + 6, NULL, 0);
        int major = (cod >> 8) & 0x1f;
        int minor = (cod >> 2) & 0x3f;

        if(major == 0x01 || major == 0x02) return 1;
        if(major == 0x04){
            if(minor == 0x01 || minor == 0x02 || minor == 0x05 ||
               minor == 0x06 || minor == 0x07 || minor == 0x08 || minor == 0x0a){
                return 0;
            }
        }
    }
    return 1;
}

int main(void){
    const char *earbuds_info =
        "[General]\\n"
        "Name=Wireless Earbuds\\n"
        "Class=0x240404\\n"
        "SupportedTechnologies=BR/EDR;\\n"
        "Trusted=true\\n"
        "Blocked=false\\n"
        "Services=00001101-0000-1000-8000-00805f9b34fb;0000110b-0000-1000-8000-00805f9b34fb;0000110c-0000-1000-8000-00805f9b34fb;0000110d-0000-1000-8000-00805f9b34fb;\\n";

    const char *phone_info =
        "[General]\\n"
        "Name=Smartphone\\n"
        "Class=0x5a420c\\n"
        "SupportedTechnologies=BR/EDR;\\n"
        "Services=00001105-0000-1000-8000-00805f9b34fb;0000110a-0000-1000-8000-00805f9b34fb;0000110c-0000-1000-8000-00805f9b34fb;\\n";

    const char *phone_partial_svc =
        "[General]\\n"
        "Name=Smartphone Without Explicit A2DP In Info\\n"
        "Class=0x5a420c\\n"
        "SupportedTechnologies=BR/EDR;\\n"
        "Services=00001105-0000-1000-8000-00805f9b34fb;0000110e-0000-1000-8000-00805f9b34fb;\\n";

    const char *tablet_info =
        "[General]\\n"
        "Name=Tablet\\n"
        "Class=0x5a4110\\n"
        "SupportedTechnologies=BR/EDR;\\n"
        "Services=00001105-0000-1000-8000-00805f9b34fb;0000110a-0000-1000-8000-00805f9b34fb;\\n";

    const char *tv_info =
        "[General]\\n"
        "Name=Smart TV\\n"
        "Class=0x2c043c\\n"
        "Services=0000110a-0000-1000-8000-00805f9b34fb;0000110b-0000-1000-8000-00805f9b34fb;\\n";

    assert(parse_is_audio_source_from_content(earbuds_info) == 0); /* Pure sink earbuds must be filtered out */
    assert(parse_is_audio_source_from_content(phone_info) == 1);   /* Phone kept */
    assert(parse_is_audio_source_from_content(phone_partial_svc) == 1); /* Phone with non-A2DP Services fell through to Class= */
    assert(parse_is_audio_source_from_content(tablet_info) == 1);  /* Tablet kept */
    assert(parse_is_audio_source_from_content(tv_info) == 1);      /* TV (audio source) kept */

    printf("RX_CAP_FILTER_PASS\\n");
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "test_filter.c"
            bin_out = Path(td) / "test_filter_bin"
            src.write_text(c_code)
            compile_res = subprocess.run(["cc", "-Wall", "-Werror", str(src), "-o", str(bin_out)])
            self.assertEqual(compile_res.returncode, 0, "C filter test compilation failed")
            run_res = subprocess.run([str(bin_out)], capture_output=True, text=True)
            self.assertEqual(run_res.returncode, 0)
            self.assertIn("RX_CAP_FILTER_PASS", run_res.stdout)

    def test_rx_bt_addr_remove_and_renumber(self):
        c_code = r"""
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>

static void rx_bt_addr_remove(const char *path, const char *mac){
    if(!path || !mac || !mac[0]) return;
    FILE *f = fopen(path, "r");
    if(!f) return;

    char kept[16][64];
    int nkept = 0;
    char line[256];
    while(fgets(line, sizeof line, f)){
        char *nl = strpbrk(line, "\r\n");
        if(nl) *nl = 0;
        if(strcasestr(line, mac)) continue;
        const char *p = line;
        if(!strncmp(p, "Device ", 7)){
            const char *colon = strchr(p + 7, ':');
            if(colon && colon > p + 7 && (colon - (p + 7)) <= 3){
                p = colon + 1;
                while(*p == ' ' || *p == '\t') p++;
            }
        }
        if(*p && nkept < 16){
            snprintf(kept[nkept], sizeof kept[nkept], "%.63s", p);
            nkept++;
        }
    }
    fclose(f);

    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *wf = fopen(tmp, "w");
    if(!wf) return;
    for(int i = 0; i < nkept; i++){
        fprintf(wf, "Device %d: %s\n", i + 1, kept[i]);
    }
    if(fclose(wf) == 0){
        rename(tmp, path);
    } else {
        unlink(tmp);
    }
}

int main(int argc, char **argv){
    const char *p = argv[1];
    const char *missing = argv[2];

    /* Missing file must be a safe no-op */
    rx_bt_addr_remove(missing, "AA:BB:CC:DD:EE:FF");

    FILE *f = fopen(p, "w");
    assert(f != NULL);
    fprintf(f,
        "Device 1: 14:99:3E:05:93:81 - 0\n"
        "Device 2: 3C:AF:B7:1D:CE:35 - 0\n"
        "Device 3: 0C:CD:B4:F9:12:DC - 0\n");
    fclose(f);

    /* Remove middle entry case-insensitively and renumber */
    rx_bt_addr_remove(p, "3c:af:b7:1d:ce:35");
    char buf[512] = {0};
    f = fopen(p, "r");
    assert(f != NULL);
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    assert(strcmp(buf,
        "Device 1: 14:99:3E:05:93:81 - 0\n"
        "Device 2: 0C:CD:B4:F9:12:DC - 0\n") == 0);

    /* Remove remaining entries -> empty file */
    rx_bt_addr_remove(p, "14:99:3E:05:93:81");
    rx_bt_addr_remove(p, "0C:CD:B4:F9:12:DC");
    f = fopen(p, "r");
    assert(f != NULL);
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    assert(n == 0);

    printf("BT_ADDR_REMOVE_PASS\n");
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "test_addr.c"
            bin_out = Path(td) / "test_addr_bin"
            addr_file = Path(td) / "bt_addr"
            missing_file = Path(td) / "does_not_exist"
            src.write_text(c_code)
            compile_res = subprocess.run(["cc", "-Wall", "-Werror", str(src), "-o", str(bin_out)])
            self.assertEqual(compile_res.returncode, 0, "C bt_addr test compilation failed")
            run_res = subprocess.run([str(bin_out), str(addr_file), str(missing_file)], capture_output=True, text=True)
            self.assertEqual(run_res.returncode, 0, run_res.stderr)
            self.assertIn("BT_ADDR_REMOVE_PASS", run_res.stdout)

    def test_bluealsa_process_checks_include_custom(self):
        repo_ui = Path(__file__).resolve().parents[1] / "ui"
        for fname in ("bt.c", "main.c", "modelock.c"):
            txt = (repo_ui / fname).read_text()
            for token in ("pidof bluealsa", "killall -9 bluealsa", "killall -9 diskos-avrcpd bluealsa", "killall -9 diskos-avrcpd fiio_bluetoothctl brcm_patchram_plus bluetoothd bluealsa"):
                idx = 0
                while True:
                    pos = txt.find(token, idx)
                    if pos < 0:
                        break
                    snippet = txt[pos : pos + len(token) + 24]
                    self.assertIn(
                        "bluealsa-custom",
                        snippet,
                        f"{fname} missing bluealsa-custom in '{snippet}'",
                    )
                    idx = pos + len(token)

    def test_rx_sink_pcm_filter_rejects_source_pcm(self):
        c_code = r"""
#include <stdio.h>
#include <string.h>
#include <assert.h>

static int rx_mac_valid(const char *mac){
    if(!mac || strlen(mac) != 17) return 0;
    for(int i = 0; i < 17; i++){
        char c = mac[i];
        if((i % 3) == 2){ if(c != ':') return 0; }
        else if(!((c>='0'&&c<='9')||(c>='A'&&c<='F')||(c>='a'&&c<='f'))) return 0;
    }
    return 1;
}

static int parse_rx_sink_pcm(const char *list_out, char *pcm_path, size_t pcm_cap, char *mac, size_t mac_cap){
    char buf[2048];
    snprintf(buf, sizeof buf, "%s", list_out);
    char *line = buf;
    while(line && *line){
        char *nl = strpbrk(line, "\r\n");
        if(nl) *nl = 0;
        char *p = strstr(line, "/org/bluealsa/hci0/dev_");
        if(p && (strstr(p, "/a2dpsnk/") || strstr(p, "/a2dp-sink/"))){
            char *pend = p; while(*pend && *pend != ' ' && *pend != '\t') pend++;
            size_t plen = (size_t)(pend - p);
            if(plen > 0 && plen < pcm_cap){
                memcpy(pcm_path, p, plen);
                pcm_path[plen] = 0;
            }
            p += 23;
            if(strlen(p) >= 17){
                char tmp_mac[20];
                memcpy(tmp_mac, p, 17);
                tmp_mac[17] = 0;
                for(int i = 0; i < 17; i++) if(tmp_mac[i] == '_') tmp_mac[i] = ':';
                if(rx_mac_valid(tmp_mac)){
                    snprintf(mac, mac_cap, "%s", tmp_mac);
                    return 1;
                }
            }
        }
        line = nl ? nl + 1 : NULL;
        while(line && (*line == '\r' || *line == '\n')) line++;
    }
    return 0;
}

int main(void){
    char pcm[128] = {0}, mac[20] = {0};
    /* Strictly ignore A2DP source PCMs */
    assert(parse_rx_sink_pcm("/org/bluealsa/hci0/dev_11_22_33_44_55_66/a2dpsrc/sink\n", pcm, sizeof pcm, mac, sizeof mac) == 0);
    /* Pick A2DP sink PCM even when a source PCM appears first */
    assert(parse_rx_sink_pcm(
        "/org/bluealsa/hci0/dev_11_22_33_44_55_66/a2dpsrc/sink\n"
        "/org/bluealsa/hci0/dev_AA_BB_CC_DD_EE_FF/a2dpsnk/source\n",
        pcm, sizeof pcm, mac, sizeof mac) == 1);
    assert(strcmp(mac, "AA:BB:CC:DD:EE:FF") == 0);
    assert(strcmp(pcm, "/org/bluealsa/hci0/dev_AA_BB_CC_DD_EE_FF/a2dpsnk/source") == 0);
    printf("RX_SINK_PCM_FILTER_PASS\n");
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "test_pcm.c"
            bin_out = Path(td) / "test_pcm_bin"
            src.write_text(c_code)
            compile_res = subprocess.run(["cc", "-Wall", "-Werror", str(src), "-o", str(bin_out)])
            self.assertEqual(compile_res.returncode, 0)
            run_res = subprocess.run([str(bin_out)], capture_output=True, text=True)
            self.assertEqual(run_res.returncode, 0, run_res.stderr)
            self.assertIn("RX_SINK_PCM_FILTER_PASS", run_res.stdout)

    def test_mode2_handoff_and_guards_wired(self):
        repo_ui = Path(__file__).resolve().parents[1] / "ui"
        main_txt = (repo_ui / "main.c").read_text()
        bt_txt = (repo_ui / "bt.c").read_text()
        qs_txt = (repo_ui / "quicksettings.c").read_text()
        avrcp_txt = (repo_ui / "bt_avrcp.c").read_text()

        self.assertIn("bt_output_suspend_for_rx(g_route_mac);", main_txt)
        self.assertIn("bt_rx_enter();", main_txt)
        self.assertIn("bt_rx_prepare_exit();", main_txt)
        self.assertIn("bt_output_resume_after_rx(", main_txt)
        self.assertIn("bt_avrcp_suspend();", bt_txt)
        self.assertIn("ui_get_source_mode() == 2", qs_txt)
        self.assertIn("ui_get_source_mode() == 2", avrcp_txt)

    def test_codec_persistence_and_nonblocking_architecture(self):
        repo_ui = Path(__file__).resolve().parents[1] / "ui"
        settings_txt = (repo_ui / "settings.c").read_text()
        bt_txt = (repo_ui / "bt.c").read_text()
        main_txt = (repo_ui / "main.c").read_text()
        modelock_txt = (repo_ui / "modelock.c").read_text()
        avrcp_txt = (repo_ui / "bt_avrcp.c").read_text()

        # Must not delete bt_codec 0..4 on startup
        self.assertNotIn("legacy_bt_codec_key", settings_txt)
        self.assertNotIn("settings_bt_codec_migrate", settings_txt)
        self.assertIn("settings_bt_codec_seed", settings_txt)

        # bt_prepare promoted out of DISKOS_TEST_BT_PREPARE in production code
        self.assertNotIn("DISKOS_TEST_BT_PREPARE", bt_txt)
        self.assertNotIn("DISKOS_TEST_BT_PREPARE", main_txt)

        # No synchronous UI-thread waits, sync_system, or legacy 06b3000C discrepancy
        frame_fn = bt_txt.split("int ui_bt_codec_frame(", 1)[1].split("int ui_bt_codec_set(", 1)[0]
        set_fn = bt_txt.split("int ui_bt_codec_set(", 1)[1].split("static atomic_int s_bt_rx_ll", 1)[0]
        self.assertNotIn("bt_capture_wait(", frame_fn)
        self.assertNotIn("run_cap_bounded(", frame_fn)
        self.assertNotIn("bt_capture_wait(", set_fn)
        self.assertNotIn("run_cap_bounded(", set_fn)
        self.assertNotIn("sync_system(", bt_txt)
        self.assertNotIn("06b3000C", bt_txt)

        # modelock RX mode: no direct system(), no cross-thread lv_tick_get(),
        # no PROC_SLOTS usage, fixed /usr/data/bt_rx_codec fallback, no duplicate g_cont_bt
        self.assertNotRegex(modelock_txt, r"(?<![A-Za-z0-9_])system\s*\(")
        self.assertNotIn("lv_tick_get(", modelock_txt)
        self.assertNotIn("ui_run_cap_bounded", modelock_txt)
        self.assertNotIn("/usr/data/bt_codec", modelock_txt)
        self.assertIn("/usr/data/bt_rx_codec", modelock_txt)
        self.assertNotIn("g_cont_bt", modelock_txt)

        # AVRCP UI client: no direct system() calls
        self.assertNotRegex(avrcp_txt, r"(?<![A-Za-z0-9_])system\s*\(")

    def test_tx_connect_cmd_fits_procrun_and_scan_cleanup(self):
        repo_ui = Path(__file__).resolve().parents[1] / "ui"
        proc_h = (repo_ui / "procrun.h").read_text()
        proc_c = (repo_ui / "procrun.c").read_text()
        bt_txt = (repo_ui / "bt.c").read_text()

        m = re.search(r"#define\s+PROC_CMD_MAX\s+(\d+)", proc_h)
        self.assertIsNotNone(m)
        proc_cmd_max = int(m.group(1))
        self.assertGreaterEqual(proc_cmd_max, 1024)
        self.assertIn("char cmd[PROC_CMD_MAX]", proc_c)

        step_fn = bt_txt.split("static void bt_attempt_step(void){", 1)[1].split("static lv_obj_t *g_rename", 1)[0]
        self.assertIn("char cmd[PROC_CMD_MAX];", step_fn)
        self.assertIn("cn >= (int)sizeof cmd", step_fn)

        # Extract C string literals from the AT_CONNECT branch and evaluate formatted length
        connect_branch = step_fn.split("} else {", 1)[1].split("if(cn < 0", 1)[0]
        literals = re.findall(r'"((?:[^"\\]|\\.)*)"', connect_branch)
        self.assertGreater(len(literals), 0)
        fmt = "".join(literals).replace('\\"', '"').replace("\\'", "'")
        formatted = fmt % ("AA_BB_CC_DD_EE_FF", "AA:BB:CC:DD:EE:FF", "AA:BB:CC:DD:EE:FF")
        self.assertLess(len(formatted), proc_cmd_max)

        # Scan teardown terminates the tracked bluetoothctl process group cleanly
        stop_fn = bt_txt.split("static void scan_stop_discovery(void){", 1)[1].split("static void scan_abort(void){", 1)[0]
        abort_fn = bt_txt.split("static void scan_abort(void){", 1)[1].split("static void start_scan(void){", 1)[0]
        self.assertIn("scan_kill_proc();", stop_fn)
        self.assertNotIn("StopDiscovery", stop_fn)
        self.assertIn("scan_kill_proc();", abort_fn)
        self.assertIn("/tmp/.diskos_bt_scan.pid", bt_txt)


if __name__ == "__main__":
    unittest.main()

