# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 diskOS contributors
"""Tests for the v7 stepwise kseg0 flasher protocol, trimming, plan v2, and progress tailing."""
import hashlib
import json
import os
from pathlib import Path
import queue
import re
import struct
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from diskos_installer import basegate, bundle, errors, flash_child, flasher
from diskos_installer.reporter import QueueReporter

ROOT = Path(__file__).resolve().parents[1]
from diskos_installer import service, state


def _make_squashfs_file(path, payload_len, pad_to=flasher.IMG_SIZE, extra_tail=b""):
    data = bytearray(max(payload_len, 96))
    data[0:4] = b"hsqs"
    struct.pack_into("<Q", data, 40, payload_len)
    for i in range(96, len(data)):
        data[i] = (i * 17 + 3) & 0xFF
    with open(path, "wb") as f:
        f.write(data)
        if pad_to and pad_to > len(data):
            f.truncate(pad_to)
        if extra_tail:
            f.seek(pad_to)
            f.write(extra_tail)
    return bytes(data)


def _fake_v7_writer(path, tool=7, variant=1, schema=2, start=80, max_blocks=768):
    blob = b"\x00" * 64 + struct.pack(
        "<8I", 0x44574744, tool, variant, schema, start, max_blocks, 0xA0B00000, 0xA0A00000
    ) + b"\x00" * 64
    path.write_bytes(blob)
    return hashlib.sha256(blob).hexdigest()


class FlasherV7Tests(unittest.TestCase):
    def test_matches_proto_h_and_chips_h(self):
        proto = (ROOT / "flash/writer/proto.h").read_text(encoding="ascii")
        defs = {}
        for line in proto.splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[0] == "#define":
                val = parts[2].rstrip("u")
                try:
                    defs[parts[1]] = int(val, 16 if val.startswith("0x") else 10)
                except ValueError:
                    pass
        mapping = {
            "PROTO_VERSION": basegate.PROTO_V7_VERSION,
            "PLAN_MAGIC": basegate.PLAN_V7_MAGIC,
            "STATUS_MAGIC": basegate.STATUS_V7_MAGIC,
            "PLAN_SIZE": basegate.PLAN_V7_SIZE,
            "CMD_PROBE": basegate.CMD_PROBE,
            "CMD_WRITE": basegate.CMD_WRITE,
            "CMD_GATE": basegate.CMD_GATE,
            "FLAG_SKIP_SAME": basegate.FLAG_SKIP_SAME,
            "MTD2_FIRST": basegate.MTD2_FIRST,
            "MTD2_BLOCKS": basegate.MTD2_BLOCKS,
            "WR_MAX_BLOCKS": basegate.WR_MAX_BLOCKS,
            "BLOCK_SIZE": basegate.BLOCK_SIZE,
        }
        for name in (
            "S_MAGIC", "S_VERSION", "S_STATE", "S_ERROR", "S_DETAIL", "S_STEPS", "S_ERASED",
            "S_NAND_ID", "S_A0", "S_B0", "S_CONFIG0", "S_CPCCR", "S_CPAPCR", "S_CPMPCR",
            "S_DONE", "S_WRITTEN", "S_SKIPPED", "S_RETRIED", "S_ECC_FIXED", "S_NBAD",
            "S_PHYS", "S_HASHED", "S_TOTAL", "S_CP0_STATUS", "S_IMG_SHA", "S_FINAL_SHA",
            "S_BASE", "S_CYCLES", "S_ECC_UNCOR", "S_ECC_UNCOR_PG", "S_VARIANT", "S_BAD",
            "ST_NEW", "ST_GATE", "ST_IMAGE", "ST_SCAN", "ST_WRITE", "ST_FINAL", "ST_DONE", "ST_FAILED",
            "E_OK", "E_PLAN", "E_NAND_ID", "E_SFC", "E_POWERON_STATE", "E_IMAGE_SHA",
            "E_BASE_HEADER", "E_BASE_MISMATCH", "E_BASE_ECC", "E_TOO_MANY_BAD",
            "E_OOB_UNSTABLE", "E_UNLOCK", "E_BLOCK", "E_NO_SPACE", "E_FINAL", "E_STATE",
        ):
            mapping[name] = getattr(basegate, name)
        for k, v in mapping.items():
            self.assertEqual(defs.get(k), v, k)
        # Ensure errors.DEVICE_V7_ERROR_CODES covers every E_* constant in proto.h
        e_codes = {v for k, v in defs.items() if k.startswith("E_")}
        self.assertEqual(set(errors.DEVICE_V7_ERROR_CODES.keys()), e_codes)

        chips = (ROOT / "flash/writer/chips.h").read_text(encoding="ascii")
        chip_ids = {int(m, 16) for m in re.findall(r"\{0x([0-9a-fA-F]+),", chips)}
        self.assertEqual(len(chip_ids), 21)
        self.assertEqual(set(basegate.NAND_CHIPS.keys()), chip_ids)

    def test_trimmed_block_count_and_tail_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "img.bin"
            # 10.5 MiB squashfs padded to 96 MiB -> trims to 84 blocks
            payload_len = 83 * 131072 + 4096
            _make_squashfs_file(p, payload_len, pad_to=flasher.IMG_SIZE)
            nblocks, trimmed = basegate.trimmed_block_count(str(p))
            self.assertEqual(nblocks, 84)
            self.assertEqual(trimmed, 84 * 131072)

            # Non-zero byte in zero-padded tail must be refused
            with open(p, "r+b") as f:
                f.seek(trimmed + 1024)
                f.write(b"\x01")
            with self.assertRaisesRegex(ValueError, "non-zero"):
                basegate.trimmed_block_count(str(p))

            # Bad magic refused
            p_bad = Path(tmp) / "bad.bin"
            p_bad.write_bytes(b"NOPE" + b"\x00" * 131068)
            with self.assertRaisesRegex(ValueError, "bad magic"):
                basegate.trimmed_block_count(str(p_bad))

    def test_build_plan_v2_all_bases(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "img.bin"
            payload_len = 5 * 131072 - 1024
            _make_squashfs_file(p, payload_len, pad_to=flasher.IMG_SIZE)
            with open(p, "rb") as f:
                want_img_sha = hashlib.sha256(f.read(5 * 131072)).digest()

            for ver, entry in basegate.CATALOGUE.items():
                plan_bytes, img_sha, nblocks = basegate.build_plan_v2(ver, str(p))
                self.assertEqual(len(plan_bytes), 256)
                self.assertEqual(nblocks, 5)
                self.assertEqual(img_sha, want_img_sha)
                hdr = struct.unpack_from("<8I", plan_bytes, 0)
                self.assertEqual(hdr, (0x50574644, 2, 256, 2, 5, 1, 4, 1))
                self.assertEqual(plan_bytes[32:64], want_img_sha)
                off = 64
                for part in basegate.PARTS:
                    plen = struct.unpack_from("<I", plan_bytes, off)[0]
                    psha = plan_bytes[off + 4:off + 36].hex()
                    self.assertEqual((plen, psha), entry[part])
                    off += 36
                self.assertEqual(plan_bytes[172:188], entry["id"].encode("ascii").ljust(16, b"\x00"))
                self.assertEqual(plan_bytes[188:220], basegate.catalogue_fingerprint())
                self.assertEqual(plan_bytes[220:224], b"\x00" * 4)
                self.assertEqual(plan_bytes[224:256], hashlib.sha256(plan_bytes[:224]).digest())

    def test_flash_v7_happy_path_and_fail_closed_cases(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            img = root / "diskos.bin"
            _make_squashfs_file(img, 3 * 131072 + 512, pad_to=flasher.IMG_SIZE)
            writer = root / "my_write7_dram.bin"
            wsha = _fake_v7_writer(writer)
            spl = root / "disc_spl_lpddr3.bin"
            spl.write_bytes(b"SPL")

            with open(img, "rb") as f:
                trimmed_sha = hashlib.sha256(f.read(4 * 131072)).digest()

            def make_status(state, err, detail=0, erased=0, written=0, skipped=0, final_sha=trimmed_sha, match_base="257"):
                buf = bytearray(512)
                struct.pack_into("<8I", buf, 0, basegate.STATUS_V7_MAGIC, 2, state, err, detail, 12, erased, 0xC892)
                struct.pack_into("<8I", buf, basegate.S_DONE * 4, 4 if state == 6 else 0, written, skipped, 0, 1, 1, 80, 0)
                buf[basegate.S_FINAL_SHA * 4:basegate.S_FINAL_SHA * 4 + 32] = final_sha
                if match_base:
                    for i, part in enumerate(basegate.PARTS):
                        plen, psha = basegate.CATALOGUE[match_base][part]
                        off = (basegate.S_BASE + i * 10) * 4
                        struct.pack_into("<2I", buf, off, plen, 0)
                        buf[off + 8:off + 40] = bytes.fromhex(psha)
                return bytes(buf)

            def native_map(name):
                if name == "usbboot":
                    return str(root / "usbboot")
                if name == flasher.WRITER_V7_NAME:
                    return str(writer)
                if name == "disc_spl_lpddr3.bin":
                    return str(spl)
                raise AssertionError(name)

            rep = QueueReporter(queue.Queue())
            with mock.patch.object(flasher, "WRITER_SHA256", wsha), \
                    mock.patch.object(flasher, "WRITER_V7_SHA256", wsha), \
                    mock.patch.object(flasher, "preflight"), \
                    mock.patch.object(bundle, "native", side_effect=native_map), \
                    mock.patch.object(bundle, "native_env", return_value={}), \
                    mock.patch.object(flasher, "_sleep_inhibited"):

                # 1. Happy path + progress tailing (including pre-upload ST_IMAGE -> upload_done -> ST_IMAGE status)
                def launch_ok(cmd, **kw):
                    status_p = Path(cmd[cmd.index("--status-out") + 1])
                    prog_p = Path(cmd[cmd.index("--progress-out") + 1])
                    prog_p.write_text(
                        json.dumps({"event": "spl_ok", "stage": 9}) + "\n"
                        + json.dumps({"event": "step", "state": basegate.ST_IMAGE, "hashed": 0, "total": 4 * 131072}) + "\n"
                        + json.dumps({"event": "upload_start", "total": 4 * 131072}) + "\n"
                        + json.dumps({"event": "upload", "sent": 4 * 131072, "total": 4 * 131072}) + "\n"
                        + json.dumps({"event": "upload_done", "sent": 4 * 131072, "total": 4 * 131072}) + "\n"
                        + json.dumps({"event": "step", "state": basegate.ST_IMAGE, "hashed": 4 * 131072, "total": 4 * 131072}) + "\n"
                        + json.dumps({"event": "step", "state": basegate.ST_WRITE, "done": 4, "total": 4 * 131072}) + "\n",
                        encoding="utf-8",
                    )
                    status_p.write_bytes(make_status(basegate.ST_DONE, basegate.E_OK, erased=1, written=3, skipped=1))
                    m = mock.Mock()
                    m.wait.return_value = 0
                    return m

                with mock.patch.object(flasher, "_start_child", side_effect=launch_ok):
                    res = flasher.flash(str(img), "257", rep=rep)
                self.assertEqual(res["nlogblocks"], 4)
                self.assertEqual(res["written"], 3)
                self.assertEqual(res["skipped"], 1)
                self.assertEqual(res["nand_name"], "GigaDevice GD5F2GM7UE")
                q_events = list(rep.q.queue)
                events = [e[0] for e in q_events]
                self.assertIn("progress", events)
                statuses = [e[1]["message"] for e in q_events if e[0] == "status"]
                self.assertIn("Uploading rootfs image", statuses)
                self.assertIn("Verifying uploaded image", statuses)
                self.assertIn("Writing rootfs", statuses)

                # 2. Final SHA-256 mismatch fails closed
                def launch_bad_sha(cmd, **kw):
                    Path(cmd[cmd.index("--status-out") + 1]).write_bytes(
                        make_status(basegate.ST_DONE, basegate.E_OK, erased=1, written=4, final_sha=b"\xff" * 32)
                    )
                    m = mock.Mock()
                    m.wait.return_value = 0
                    return m

                with mock.patch.object(flasher, "_start_child", side_effect=launch_bad_sha):
                    with self.assertRaises(flasher.FlashError) as caught:
                        flasher.flash(str(img), "257", rep=rep)
                    self.assertEqual(caught.exception.code, "E310")

                # 3. Base-gate refusal (erased == 0) raises BaseRefused with detected base
                def launch_refuse(cmd, **kw):
                    Path(cmd[cmd.index("--status-out") + 1]).write_bytes(
                        make_status(basegate.ST_FAILED, basegate.E_BASE_MISMATCH, detail=0, erased=0, match_base="240")
                    )
                    m = mock.Mock()
                    m.wait.return_value = 0
                    return m

                with mock.patch.object(flasher, "_start_child", side_effect=launch_refuse):
                    with self.assertRaises(flasher.BaseRefused) as caught:
                        flasher.flash(str(img), "257", rep=rep)
                    self.assertEqual(caught.exception.verdict["matched_base"], "240")
                    self.assertIn("V2.40", str(caught.exception))

                # 4. Refusal claiming erased != 0 raises E321
                def launch_dirty_refuse(cmd, **kw):
                    Path(cmd[cmd.index("--status-out") + 1]).write_bytes(
                        make_status(basegate.ST_FAILED, basegate.E_BASE_MISMATCH, detail=0, erased=1, match_base="240")
                    )
                    m = mock.Mock()
                    m.wait.return_value = 0
                    return m

                with mock.patch.object(flasher, "_start_child", side_effect=launch_dirty_refuse):
                    with self.assertRaises(flasher.FlashError) as caught:
                        flasher.flash(str(img), "257", rep=rep)
                    self.assertEqual(caught.exception.code, "E321")

    def test_backup_committed_on_v7_proven_base_write_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            img = root / "stock.bin"
            _make_squashfs_file(img, 2 * 131072, pad_to=flasher.IMG_SIZE)
            rep = QueueReporter(queue.Queue())
            with mock.patch.dict(os.environ, {"DISKOS_INSTALLER_HOME": str(root / "state")}):
                old, _ = state.stage_stock_generation(str(img), {"main_os_ver": "257"})
                state.promote_generation(old)
                pending, _ = state.stage_stock_generation(str(img), {"main_os_ver": "257"})
                err = flasher.FlashError("block write failed", code="E310", action=errors.RECOVERABLE)
                err.verdict = {"magic": basegate.STATUS_V7_MAGIC, "matched_base": "257", "error": basegate.E_BLOCK}
                with mock.patch.object(flasher, "flash", side_effect=err):
                    with self.assertRaises(flasher.FlashError):
                        service._flash_with_backup(str(img), "257", pending, "last-flash.log", rep)
                self.assertEqual(state.current_generation(), pending)

    def test_flash_child_accepts_v7_session_argv(self):
        cmd = flasher._flash_v7_command(
            "/abs/usbboot.exe", "/abs/spl.bin", "/abs/writer.bin", "/abs/plan.bin",
            "/abs/status.bin", "/abs/progress.jsonl", image_path="/abs/img.bin", image_bytes=524288,
        )
        self.assertEqual(len(cmd), 19)
        self.assertEqual(flash_child.validate_command(cmd), cmd)
        with self.assertRaises(ValueError):
            flash_child.validate_command(cmd[:-1] + ["not-a-number"])

    def test_refusal_upgrade_steps(self):
        st_old = {"error": basegate.E_BASE_MISMATCH, "matched_base": "257"}
        steps = basegate.refusal_action_v2(st_old, "273")
        self.assertIn("To upgrade from V2.57 to V2.73:", steps)
        for n in ("1.", "2.", "3.", "4.", "5."):
            self.assertIn(n, steps)
        self.assertIn("select V2.57", steps)

        st_new = {"error": basegate.E_BASE_MISMATCH, "matched_base": "273"}
        steps_down = basegate.refusal_action_v2(st_new, "257")
        self.assertIn("already on V2.73", steps_down)
        self.assertIn("Select V2.73", steps_down)

        st_unk = {"error": basegate.E_BASE_MISMATCH, "matched_base": None}
        steps_unk = basegate.refusal_action_v2(st_unk, "273")
        self.assertIn("official V2.73 update .zip", steps_unk)

        legacy = {"result": 0xDEAD0008, "matched_base": "240"}
        self.assertIn("To upgrade from V2.40 to V2.73:", basegate.refusal_action(legacy, "273"))

    def test_progress_tailer_verbose_mb_and_blocks(self):
        with tempfile.TemporaryDirectory() as tmp:
            prog_p = Path(tmp) / "progress.jsonl"
            rep = QueueReporter(queue.Queue())
            total_b = 64 * 131072  # 8.0 MiB
            tailer = flasher._ProgressTailer(str(prog_p), rep, 64, 24 * 1024 * 1024)
            events = [
                {"event": "spl_ok", "stage": 9},
                {"event": "step", "state": basegate.ST_GATE, "hashed": 12 * 1024 * 1024, "total": 24 * 1024 * 1024},
                {"event": "upload_start", "total": total_b},
                {"event": "upload", "sent": 4 * 1024 * 1024, "total": total_b},
                {"event": "upload_done", "sent": total_b, "total": total_b},
                {"event": "step", "state": basegate.ST_IMAGE, "hashed": 4 * 1024 * 1024, "total": total_b},
                {"event": "step", "state": basegate.ST_SCAN},
                {"event": "step", "state": basegate.ST_WRITE, "done": 32, "written": 20, "skipped": 12, "retried": 1},
                {"event": "step", "state": basegate.ST_FINAL, "hashed": total_b, "total": total_b},
            ]
            prog_p.write_text("\n".join(json.dumps(e) for e in events) + "\n", encoding="utf-8")
            tailer._drain_once(0)
            q_events = list(rep.q.queue)
            statuses = [e[1]["message"] for e in q_events if e[0] == "status"]
            logs = [e[1]["line"] for e in q_events if e[0] == "log"]
            self.assertIn("Uploading rootfs image", statuses)
            self.assertIn("Verifying uploaded image", statuses)
            self.assertIn("Writing rootfs", statuses)
            self.assertTrue(any("12.0 / 24.0 MB" in s for s in statuses))
            self.assertTrue(any("4.0 / 8.0 MB" in s and "Uploading rootfs image:" in s for s in statuses))
            self.assertTrue(any("32/64 blocks" in s and "20 written, 12 unchanged, 1 retried" in s for s in statuses))
            self.assertTrue(any("Verifying written rootfs: 8.0 / 8.0 MB (100%)" in s for s in statuses))
            self.assertTrue(any("SPL stage-1 OK" in l for l in logs))
            self.assertTrue(any("upload complete: 8.00 MB" in l for l in logs))
            self.assertTrue(any("scanning NAND mtd2" in l for l in logs))


if __name__ == "__main__":
    unittest.main()
