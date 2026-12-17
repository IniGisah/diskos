# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the real transport against native mocks; never open USB devices."""
import json
from pathlib import Path
import os
import struct
import subprocess
import sys
import tempfile
import unittest


@unittest.skipUnless(sys.platform.startswith('linux'), 'Linux native harness')
class TransportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = str(Path(cls.tmp.name) / 'transport')
        subprocess.run(['gcc', '-O2', '-std=c99', '-ffunction-sections', '-fdata-sections',
                        '-I/usr/include/libusb-1.0', str(Path(__file__).with_name('usbboot_transport_mock.c')),
                        '-Wl,--gc-sections', '-o', cls.exe], check=True, capture_output=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_case(self, case, *args):
        return subprocess.run([self.exe, str(case), *map(str, args)],
                              capture_output=True, text=True, timeout=3,
                              env={**os.environ, 'USBBOOT_RETRIES': '5'})

    def test_bulk_progress_and_failures_both_directions(self):
        for direction in (0, 1):
            for case in (1, 2, 3, 4, 5, 6, 17, 18):
                with self.subTest(case=case, direction=direction):
                    p = self.run_case(case, direction)
                    self.assertEqual(p.returncode, 0 if case == 1 else 1, p.stderr)
                    self.assertEqual(p.stderr.count('bulk-call='), 4 if case == 1 else 2 if case == 6 else 1)
                    if case == 6: self.assertIn('deadline exceeded', p.stderr)

    def test_rediscovery_and_observation(self):
        for case, message in ((7, 'reconnect-ms=200'), (8, 'changed physical location'),
                              (9, 'Ambiguous'), (10, 'deadline exceeded'),
                              (14, 'descriptor failed'), (15, 'port path'), (16, 'changed physical location')):
            with self.subTest(case=case):
                p = self.run_case(case)
                self.assertEqual(p.returncode, 0 if case == 7 else 1, p.stderr)
                self.assertIn(message, p.stderr)
        p = self.run_case(7)
        self.assertIn('target=absent old-handle=-4', p.stderr)
        self.assertIn('target=changed-location', self.run_case(8).stderr)
        self.assertIn('target=ambiguous', self.run_case(9).stderr)

    def test_start_never_replayed(self):
        for case in (11, 12, 21):
            p = self.run_case(case)
            self.assertEqual(p.returncode, 0 if case == 12 else 1)
            self.assertEqual(p.stderr.count('control='), 1)
        self.assertIn('old-handle=1', self.run_case(12).stderr)

    def test_observation_errors_allow_wait_and_readback(self):
        for case, error in ((22, 'enumeration failed'), (23, 'descriptor failed'),
                            (24, 'port path')):
            with self.subTest(case=case), tempfile.TemporaryDirectory() as tmp:
                readback = Path(tmp) / 'readback'
                p = self.run_case(case, '--observe-start1', '--start1', '0xa0c00030',
                                  '-v', '--wait', 2, '--addr', '0xa0a00000',
                                  '--length', 10, '--upload', readback)
                self.assertEqual(p.returncode, 0, p.stderr)
                self.assertIn(error, p.stderr)
                self.assertIn('wait=2', p.stderr)
                self.assertEqual(readback.read_bytes(), b'X' * 10)
                self.assertEqual(p.stderr.count('control=4 '), 1)

    def test_observation_opt_in_and_writer_exclusion(self):
        for flags, expected in (((), 0), (('--observe-stage1',), 3),
                                (('--observe-start1',), 6)):
            with self.subTest(flags=flags), tempfile.TemporaryDirectory() as tmp:
                pattern, readback = Path(tmp) / 'pattern', Path(tmp) / 'readback'
                pattern.write_bytes(b'X' * 10)
                p = self.run_case(13, '-v', *flags, '--stage1', pattern, '--wait', 2,
                                  '--addr', '0xa0c00000', '--download', pattern,
                                  '--start1', '0xa0c00030', '--wait', 1080,
                                  '--addr', '0xa0a00000', '--length', 10, '--upload', readback)
                self.assertEqual(p.returncode, 0, p.stderr)
                self.assertEqual(readback.read_bytes(), pattern.read_bytes())
                self.assertEqual(p.stderr.count('get-configuration'), expected)
                self.assertEqual(p.stderr.count('scan='), expected + 1)
                self.assertEqual(p.stderr.count('control=4 '), 2)

    def test_linux_existing_option_sequence_and_no_partial_replay(self):
        with tempfile.TemporaryDirectory() as tmp:
            pattern, readback = Path(tmp) / 'pattern', Path(tmp) / 'readback'
            pattern.write_bytes(b'X' * 10)
            p = self.run_case(13, '-v', '--cpu', 'x2000', '--stage1', pattern, '--wait', 0,
                              '--renumerate', '--addr', '0xa1000000', '--download', pattern,
                              '--length', 10, '--upload', readback, '--flush-caches',
                              '--med', 6, '--ops', '0x60000', '--handshake', 0, '--strcmd')
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertEqual(readback.read_bytes(), pattern.read_bytes())
            self.assertEqual(p.stderr.count('control=4 '), 1)
            p = self.run_case(19, '--stage1', pattern, '--start1', '0xa0c00030')
            self.assertEqual(p.returncode, 1, p.stderr)
            self.assertEqual(p.stderr.count('bulk-call='), 2)
            self.assertNotIn('control=4 ', p.stderr)
        for args, text in ((('--cpu', 'bad'), "not known"), (('--upload', 'unused'), 'before --upload'),
                           (('--addr', 'bad'), 'Invalid argument'), (('--help',), 'Usage: usbboot')):
            p = self.run_case(13, *args)
            self.assertEqual(p.returncode, 1)
            self.assertIn(text, p.stdout + p.stderr)

    def _make_flash_session_inputs(self, tmp, nblocks=10):
        spl = Path(tmp) / 'spl.bin'
        writer = Path(tmp) / 'writer.bin'
        plan = Path(tmp) / 'plan.bin'
        image = Path(tmp) / 'image.bin'
        status_out = Path(tmp) / 'status.bin'
        progress_out = Path(tmp) / 'progress.jsonl'
        spl.write_bytes(b'SPL!' * 200)
        writer.write_bytes(b'WRIT' * 400)
        plan_bytes = bytearray(256)
        struct.pack_into('<8I', plan_bytes, 0, 0x50574644, 2, 256, 2, nblocks, 1, 4, 1)
        plan.write_bytes(plan_bytes)
        # Image padded to 96 MiB on disk, but trimmed to nblocks * 128 KiB
        img_data = bytes([i % 251 for i in range(nblocks * 131072)]) + b'\x00' * (2 * 131072)
        image.write_bytes(img_data)
        return spl, writer, plan, image, status_out, progress_out

    def test_flash_session_happy_path_pipelined(self):
        with tempfile.TemporaryDirectory() as tmp:
            nblocks = 10
            spl, writer, plan, image, status_out, progress_out = self._make_flash_session_inputs(tmp, nblocks)
            p = self.run_case(
                30, '--flash-session',
                '--spl', spl, '--writer', writer, '--plan', plan,
                '--image', image, '--image-bytes', nblocks * 131072,
                '--status-out', status_out, '--progress-out', progress_out,
            )
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertIn(f'pipe-summary calls=5 bytes={nblocks * 131072} max_chunk=262144 max_inflight=4 flush=1 start1=7 wait_ready=6', p.stderr)
            self.assertEqual(p.stderr.count('wait-ready timeout=180000'), 6)
            raw = status_out.read_bytes()
            self.assertEqual(len(raw), 512)
            words = struct.unpack('<128I', raw)
            self.assertEqual(words[0], 0x53574644)
            self.assertEqual(words[2], 6)  # ST_DONE
            self.assertEqual(words[15], nblocks)
            events = [json.loads(line) for line in progress_out.read_text().splitlines()]
            kinds = [e['event'] for e in events]
            self.assertIn('spl_ok', kinds)
            self.assertIn('upload_start', kinds)
            self.assertIn('upload_done', kinds)
            self.assertEqual(events[-1], {'event': 'finished', 'state': 6})

    def test_flash_session_gate_refusal_skips_image_upload(self):
        with tempfile.TemporaryDirectory() as tmp:
            nblocks = 10
            spl, writer, plan, image, status_out, progress_out = self._make_flash_session_inputs(tmp, nblocks)
            p = self.run_case(
                31, '--flash-session',
                '--spl', spl, '--writer', writer, '--plan', plan,
                '--image', image, '--image-bytes', nblocks * 131072,
                '--status-out', status_out, '--progress-out', progress_out,
            )
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertIn('pipe-summary calls=0 bytes=0', p.stderr)
            words = struct.unpack('<128I', status_out.read_bytes())
            self.assertEqual(words[2], 15)  # ST_FAILED
            self.assertEqual(words[3], 7)   # E_BASE_MISMATCH
            self.assertEqual(words[6], 0)   # S_ERASED == 0

    def test_flash_session_spl_diag_failure_aborts_before_writer(self):
        with tempfile.TemporaryDirectory() as tmp:
            spl, writer, plan, image, status_out, progress_out = self._make_flash_session_inputs(tmp)
            p = self.run_case(
                32, '--flash-session',
                '--spl', spl, '--writer', writer, '--plan', plan,
                '--image', image, '--image-bytes', 10 * 131072,
                '--status-out', status_out, '--progress-out', progress_out,
            )
            self.assertEqual(p.returncode, 1)
            self.assertIn('SPL DRAM init failed', p.stderr)
            self.assertFalse(status_out.exists())

    def test_flash_session_pipelined_upload_error_cancels_inflight(self):
        with tempfile.TemporaryDirectory() as tmp:
            spl, writer, plan, image, status_out, progress_out = self._make_flash_session_inputs(tmp, nblocks=10)
            p = self.run_case(
                33, '--flash-session',
                '--spl', spl, '--writer', writer, '--plan', plan,
                '--image', image, '--image-bytes', 10 * 131072,
                '--status-out', status_out, '--progress-out', progress_out,
            )
            self.assertEqual(p.returncode, 1)
            self.assertIn('pipe-cancel', p.stderr)
            self.assertIn('Pipelined bulk OUT failed', p.stderr)
            self.assertFalse(status_out.exists())
