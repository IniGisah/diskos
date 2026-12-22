# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 diskOS contributors
"""Installed-base gate: what the Disc must already be running before a rootfs can be written, and the flash plan that
tells the NAND writer (flash/writer/) to check it.

A diskOS image replaces only the main rootfs; the kernel and the recovery system stay as they are on the Disc. So an
image built from firmware X may only be written onto a Disc whose main kernel + recovery kernel + recovery rootfs are
exactly X's. The writer checks that ON THE DEVICE, in the same USB session, before it unlocks or erases anything; this
module holds the exact identities (from FiiO's official packages, tools/base_catalogue.py) and builds/reads the plan.

Catalogue: every component reassembled from the official update packages and checked against their signed manifests
(size + SHA-256); V2.57's also measured on a real Disc. The recovery VERSION is not an identity: V2.09 ships a different
"recovery 17" build than V2.28/V2.40.
"""
import hashlib
import struct

# MAIN_OS_VER -> base. Lengths in bytes; each is what the component's own header gives (uImage size+64, squashfs
# bytes_used rounded up to 4 KiB), which is how the writer finds it on the NAND.
CATALOGUE = {
    "209": {"id": "v209-r17a", "name": "V2.09 (recovery 17, early build)",
            "main_kernel": (4415552, "f843cfcc28fe3c0d26bf27e35a2d8d595aa200ef82750200c888af5348f4f033"),
            "recovery_kernel": (4042816, "db8a2a7aaf286c381e8a760481fa13b3168a1716ef510834bdea03495a8876df"),
            "recovery_rootfs": (14151680, "367ea3159ad63c63ea8b2d752d3fa1f4d5fc292171db846c82fcfec360389331")},
    "228": {"id": "v228-r17", "name": "V2.28 (recovery 17)",
            "main_kernel": (4423744, "f3c1820f5258a319eca820e0e6d64a4bac764ae36a9eac5de05f255d8910cfeb"),
            "recovery_kernel": (4042816, "5da45c40894c2101249c91063bc164a67f850e1f0b3e7bdf39856e940c26b314"),
            "recovery_rootfs": (14151680, "b093b73076bf4e6040b0d90f8e1a042818db3a8417ea6da520d3de4c10dbb4c5")},
    "240": {"id": "v240-r17", "name": "V2.40 (recovery 17)",
            "main_kernel": (4423744, "5ce48bb5b5e2149777ed367b4bc68146ff132ec45e3a461e62c916d0a3ab2a7a"),
            "recovery_kernel": (4042816, "5da45c40894c2101249c91063bc164a67f850e1f0b3e7bdf39856e940c26b314"),
            "recovery_rootfs": (14151680, "b093b73076bf4e6040b0d90f8e1a042818db3a8417ea6da520d3de4c10dbb4c5")},
    "257": {"id": "v257-r18", "name": "V2.57 (recovery 18)",
            "main_kernel": (4423744, "1a9484efcb64c391b23910306e867cb628af07e059d0d1ccc13e85269e030ed2"),
            "recovery_kernel": (4051008, "9561ccb7ad1bd752eb421509847760a5a88d4ccb49c8a75eb6710b1e9aaf9113"),
            "recovery_rootfs": (16527360, "73b0f8e834d36c0fae9b23f8832df59195bd0f4252a42a1afe4dd15ce0898780")},
    "273": {"id": "v273-r18", "name": "V2.73 (recovery 18)",
            "main_kernel": (4423744, "74c021b70d2f13c15fb0b66f98fef0e26de49b179466fb448b0a21387a6c8153"),
            "recovery_kernel": (4051008, "9561ccb7ad1bd752eb421509847760a5a88d4ccb49c8a75eb6710b1e9aaf9113"),
            "recovery_rootfs": (16527360, "73b0f8e834d36c0fae9b23f8832df59195bd0f4252a42a1afe4dd15ce0898780")},
}
PARTS = ("main_kernel", "recovery_kernel", "recovery_rootfs")


def catalogue_fingerprint():
    """SHA-256 of the catalogue in a canonical form; recorded in every plan and backup manifest."""
    h = hashlib.sha256()
    for ver in sorted(CATALOGUE):
        e = CATALOGUE[ver]
        h.update(("%s|%s|" % (ver, e["id"])).encode())
        for p in PARTS:
            h.update(("%d:%s|" % e[p]).encode())
    return h.digest()


# ---- the flash plan the writer reads at BLOB (0xa0b00000) --------------------------------------------------------------
BLOB_MAGIC = 0x42534744      # "DGSB"
BLOB_SCHEMA = 1
BLOB_WORDS = 68


def _digest_words(hexdigest):
    """A SHA-256 as the writer holds it: 8 words, word i = big-endian bytes 4i..4i+3."""
    b = bytes.fromhex(hexdigest)
    return [int.from_bytes(b[4 * i:4 * i + 4], "big") for i in range(8)]


def build_plan(main_os_ver, image_path):
    """The immutable plan for writing `image_path` (a padded diskOS/stock rootfs image) onto a Disc that must be on the
    base of `main_os_ver`. Returns the 272-byte blob. Raises KeyError for a version without a complete base entry."""
    base = CATALOGUE[main_os_ver]
    h = hashlib.sha256()
    size = 0
    with open(image_path, "rb") as f:
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
            size += len(chunk)
    w = [BLOB_MAGIC, BLOB_SCHEMA, BLOB_WORDS * 4, 0]
    w += list(struct.unpack("<4I", base["id"].encode().ljust(16, b"\0")[:16]))
    for p in PARTS:
        length, sha = base[p]
        w += [length] + _digest_words(sha)
    w += [size] + _digest_words(h.hexdigest())
    w += list(struct.unpack(">8I", catalogue_fingerprint()))
    w += [0] * 8                                          # reserved, must be zero
    body = struct.pack("<60I", *w)
    w += list(struct.unpack(">8I", hashlib.sha256(body).digest()))
    assert len(w) == BLOB_WORDS
    return struct.pack("<%dI" % BLOB_WORDS, *w)


# ---- reading the writer's verdict ------------------------------------------------------------------------------------
G_RESULT, G_A0, G_B0, G_PART, G_ECC_CORR, G_ECC_BAD, G_IMG_SHA, G_SUBCODE, G_ERASING, G_VARIANT, G_BADPOS = \
    128, 129, 130, 131, 161, 162, 163, 171, 172, 173, 200

GATE_CODES = {
    1: "base verified",
    0x9A7E0B5E: "probe: base read (nothing checked, nothing written)",
    0xDEAD0001: "the NAND did not respond to reset",
    0xDEAD0007: "the flash plan was missing or damaged",
    0xDEAD0008: "the Disc is not on the firmware base this image was built for",
    0xDEAD0009: "the image in the device's memory is not the one the plan was made for",
    0xDEAD000A: "the NAND was not in its power-on state (ECC off or already unlocked)",
    0xDEAD000B: "a base partition has an unreadable page (uncorrectable ECC)",
    0xDEAD000C: "a base partition's bad-block marker could not be read reliably",
    0xDEAD000D: "a base partition has no good blocks",
    0xDEAD000E: "a base partition page could not be read",
    0xDEAD0010: "the kernel partition does not hold a kernel image",
    0xDEAD0011: "the recovery partition does not hold a squashfs",
    0xDEAD0012: "a base component claims to be longer than its partition",
}


def _hex(words):
    return b"".join(struct.pack(">I", x) for x in words).hex()


def read_verdict(dbg):
    """Parse the writer's 1 KiB debug block. Returns a dict: result code, observed base parts (length + sha256, for the
    parts it got to), the catalogue base they match (or None), and flags."""
    w = struct.unpack("<256I", dbg[:1024])
    obs, bad_pos = {}, {}
    for i, p in enumerate(PARTS):
        o = w[G_PART + 10 * i:G_PART + 10 * i + 10]
        if o[0]:
            obs[p] = (o[0], _hex(o[1:9]) if any(o[1:9]) else None, o[9])   # (len, sha or None, bad blocks)
        bad_pos[p] = [b for b in w[G_BADPOS + 8 * i:G_BADPOS + 8 * i + min(o[9], 8)]]
    matched = None
    if all(p in obs and obs[p][1] for p in PARTS):
        for ver, e in CATALOGUE.items():
            if all(obs[p][0] == e[p][0] and obs[p][1] == e[p][1] for p in PARTS):
                matched = ver
                break
    return {"result": w[G_RESULT], "meaning": GATE_CODES.get(w[G_RESULT], "unknown result 0x%08X" % w[G_RESULT]),
            "subcode": w[G_SUBCODE], "a0": w[G_A0], "b0": w[G_B0], "ecc_corrected": w[G_ECC_CORR],
            "ecc_bad_page": None if w[G_ECC_BAD] == 0xFFFFFFFF else w[G_ECC_BAD],
            "erase_started": w[G_ERASING] == 1, "variant": w[G_VARIANT], "observed": obs, "matched_base": matched,
            "bad_positions": bad_pos}


def refusal_upgrade_steps(have, target_ver):
    """Numbered step-by-step instructions for resolving a base-firmware mismatch."""
    want_short = CATALOGUE[target_ver]["name"].split(" ")[0]
    if have and have in CATALOGUE:
        have_short = CATALOGUE[have]["name"].split(" ")[0]
        if int(target_ver) > int(have):
            return (
                f"To upgrade from {have_short} to {want_short}:\n"
                f"1. Copy FiiO's official {want_short} update .zip to the root of your Disc's SD card.\n"
                "2. Boot the Disc into stock FiiO UI (if diskOS is installed, switch Default UI to Stock and restart, "
                "or use Restore stock firmware first).\n"
                f"3. On the Disc, open Settings > System Settings > System updates and install {want_short}.\n"
                f"4. Let {want_short} finish updating and boot once to the home screen.\n"
                f"5. Re-enter mask-ROM mode and run this installer again with {want_short} selected.\n"
                f"Or click Back and select {have_short} to install diskOS without upgrading."
            )
        return (
            f"Your Disc is already on {have_short} (newer than {want_short}):\n"
            "1. Click Back.\n"
            f"2. Select {have_short} in the firmware dropdown and use the matching {have_short} .zip.\n"
            "3. Run Install again."
        )
    return (
        f"1. Copy FiiO's official {want_short} update .zip to the root of your Disc's SD card.\n"
        "2. Install it from stock FiiO UI (Settings > System Settings > System updates) and let it boot once.\n"
        "3. Re-enter mask-ROM mode and run this installer again."
    )


def refusal_action(verdict, target_ver):
    """Structured next-step instructions for a legacy v6 BaseRefused error."""
    if verdict.get("result") == 0xDEAD0008:
        return refusal_upgrade_steps(verdict.get("matched_base"), target_ver)
    return None


def refusal_action_v2(status, target_ver):
    """Structured next-step instructions for a v7 BaseRefused error."""
    if status.get("error") in (E_BASE_MISMATCH, E_BASE_ECC):
        return refusal_upgrade_steps(status.get("matched_base"), target_ver)
    return None


def refusal_message(verdict, target_ver):
    """Plain words for a refused flash (nothing was written)."""
    want = CATALOGUE[target_ver]["name"]
    have = verdict.get("matched_base")
    if verdict["result"] == 0xDEAD0008:
        if have:
            return ("Nothing was written. This Disc is running %s, but the selected image is built for %s. "
                    "A diskOS install only replaces the main system; the kernel and recovery come from FiiO's full update."
                    % (CATALOGUE[have]["name"], want))
        return ("Nothing was written. This Disc's kernel/recovery are not a FiiO release this installer knows, "
                "so it cannot confirm the image fits.")
    if verdict["result"] == 0xDEAD000A:
        return "Nothing was written. Unplug the Disc, turn it fully off, enter boot mode again and retry."
    return "Nothing was written: %s." % verdict["meaning"]


# ---- v7 stepwise writer protocol (flash/writer/proto.h & plan.h) -------------------------------------------------------
PROTO_V7_VERSION = 2
PLAN_V7_MAGIC = 0x50574644      # "DFWP"
STATUS_V7_MAGIC = 0x53574644    # "DFWS"
PLAN_V7_SIZE = 256

CMD_PROBE = 1
CMD_WRITE = 2
CMD_GATE = 3
FLAG_SKIP_SAME = 1

MTD2_FIRST = 80
MTD2_BLOCKS = 1024
WR_MAX_BLOCKS = 768
BLOCK_SIZE = 131072
SQUASH_MAGIC = b"hsqs"

S_MAGIC = 0
S_VERSION = 1
S_STATE = 2
S_ERROR = 3
S_DETAIL = 4
S_STEPS = 5
S_ERASED = 6
S_NAND_ID = 7
S_A0 = 8
S_B0 = 9
S_CONFIG0 = 10
S_CPCCR = 11
S_CPAPCR = 12
S_CPMPCR = 13
S_DONE = 14
S_WRITTEN = 15
S_SKIPPED = 16
S_RETRIED = 17
S_ECC_FIXED = 18
S_NBAD = 19
S_PHYS = 20
S_HASHED = 21
S_TOTAL = 22
S_CP0_STATUS = 23
S_IMG_SHA = 24
S_FINAL_SHA = 32
S_BASE = 40
S_CYCLES = 72
S_ECC_UNCOR = 88
S_ECC_UNCOR_PG = 89
S_VARIANT = 90
S_BAD = 96

ST_NEW = 0
ST_GATE = 1
ST_IMAGE = 2
ST_SCAN = 3
ST_WRITE = 4
ST_FINAL = 5
ST_DONE = 6
ST_FAILED = 15

E_OK = 0
E_PLAN = 1
E_NAND_ID = 2
E_SFC = 3
E_POWERON_STATE = 4
E_IMAGE_SHA = 5
E_BASE_HEADER = 6
E_BASE_MISMATCH = 7
E_BASE_ECC = 8
E_TOO_MANY_BAD = 9
E_OOB_UNSTABLE = 10
E_UNLOCK = 11
E_BLOCK = 12
E_NO_SPACE = 13
E_FINAL = 14
E_STATE = 15

NAND_CHIPS = {
    0xC8D2: "GigaDevice GD5F2GQ4UB",
    0xC8B2: "GigaDevice GD5F2GQ4UC",
    0xC852: "GigaDevice GD5F2GQ5UE",
    0xC832: "GigaDevice GD5F2GQ5UExxH",
    0xC892: "GigaDevice GD5F2GM7UE",
    0xC222: "Macronix MX35LF2GE4AB",
    0xC226: "Macronix MX35LF2GE4AD",
    0xC2A6: "Macronix MX35UF2GE4AD",
    0xA1E2: "Paragon PN26G02AW",
    0xE572: "Dosilicon DS35Q2GA",
    0xE5F2: "Dosilicon DS35Q2GB",
    0xE522: "Dosilicon DS35Q2GA-1V8",
    0xE5B2: "Dosilicon DS35Q2GBS",
    0xCD72: "Foresee F35SQA002G",
    0x0BF2: "XTX XT26G02B",
    0x0B12: "XTX XT26G02C",
    0xBA72: "Zetta ZD35Q2GA",
    0x2C24: "XTX XT26G02E",
    0xA1E5: "FMSH FM25S02A",
    0xC952: "HeYangTek HYF2GQ4U",
    0x9CA1: "XCSP XCSP2AAWH",
}

V7_REFUSAL_ERRORS = frozenset({
    E_PLAN, E_NAND_ID, E_POWERON_STATE, E_IMAGE_SHA,
    E_BASE_HEADER, E_BASE_MISMATCH, E_BASE_ECC,
})


def trimmed_block_count(image_path):
    """Return (nblocks, trimmed_bytes) for a squashfs image (possibly zero-padded up to 96 MiB).
    Requires valid squashfs superblock, 1 <= nblocks <= WR_MAX_BLOCKS, and pure-zero trailing padding."""
    import os
    sz = os.path.getsize(image_path)
    max_bytes = WR_MAX_BLOCKS * BLOCK_SIZE
    if sz > max_bytes:
        raise ValueError(f"image size {sz} exceeds partition limit {max_bytes}")
    with open(image_path, "rb") as f:
        sb = f.read(96)
        if len(sb) < 96 or sb[:4] != SQUASH_MAGIC:
            raise ValueError("image is not a valid squashfs (bad magic)")
        bytes_used = struct.unpack_from("<Q", sb, 40)[0]
        if bytes_used < 96 or bytes_used > sz:
            raise ValueError(f"invalid squashfs bytes_used={bytes_used} (file size={sz})")
        nblocks = (bytes_used + BLOCK_SIZE - 1) // BLOCK_SIZE
        if not (1 <= nblocks <= WR_MAX_BLOCKS):
            raise ValueError(f"trimmed block count {nblocks} out of range 1..{WR_MAX_BLOCKS}")
        trimmed = nblocks * BLOCK_SIZE
        if trimmed > sz:
            raise ValueError(f"image size {sz} is shorter than {nblocks} aligned blocks ({trimmed})")
        f.seek(trimmed)
        while True:
            chunk = f.read(1 << 20)
            if not chunk:
                break
            if chunk.strip(b"\x00"):
                raise ValueError("image contains non-zero data past trimmed squashfs boundary")
    return nblocks, trimmed


def build_plan_v2(main_os_ver, image_path=None, *, nblocks=None, command=CMD_WRITE,
                  skip_same=True, blocks_per_step=4, mib_per_step=1):
    """Build the 256-byte v7 flash plan (flash/writer/plan.h).
    Returns (plan_bytes, image_sha_bytes, nblocks)."""
    base = CATALOGUE[main_os_ver]
    if command == CMD_PROBE:
        nblocks = 0
        image_sha = b"\x00" * 32
    else:
        if not image_path:
            raise ValueError("image_path is required for write/gate plans")
        if nblocks is None:
            nblocks, trimmed = trimmed_block_count(image_path)
        else:
            trimmed = nblocks * BLOCK_SIZE
        if not (1 <= nblocks <= WR_MAX_BLOCKS):
            raise ValueError(f"nblocks {nblocks} out of range 1..{WR_MAX_BLOCKS}")
        h = hashlib.sha256()
        remaining = trimmed
        with open(image_path, "rb") as f:
            while remaining > 0:
                chunk = f.read(min(1 << 20, remaining))
                if not chunk:
                    raise ValueError("unexpected EOF hashing image")
                h.update(chunk)
                remaining -= len(chunk)
        image_sha = h.digest()

    flags = FLAG_SKIP_SAME if (command == CMD_WRITE and skip_same) else 0
    buf = bytearray()
    buf += struct.pack("<8I", PLAN_V7_MAGIC, PROTO_V7_VERSION, PLAN_V7_SIZE,
                       command, nblocks, flags, blocks_per_step, mib_per_step)
    buf += image_sha
    for p in PARTS:
        length, sha_hex = base[p]
        buf += struct.pack("<I", length) + bytes.fromhex(sha_hex)
    buf += base["id"].encode("ascii").ljust(16, b"\x00")[:16]
    buf += catalogue_fingerprint()
    buf += b"\x00" * 4
    assert len(buf) == PLAN_V7_SIZE - 32
    buf += hashlib.sha256(buf).digest()
    assert len(buf) == PLAN_V7_SIZE
    return bytes(buf), image_sha, nblocks


def _le_sha_hex(words):
    return b"".join(struct.pack("<I", w) for w in words).hex()


def read_status_v2(raw):
    """Parse a v7 WR_STATUS block (>= 512 bytes) into a normalized verdict/status dict."""
    if len(raw) < 512:
        raise ValueError(f"short v7 status readback ({len(raw)} bytes)")
    w = struct.unpack_from("<128I", raw, 0)
    if len(raw) >= 640:
        bad_words = struct.unpack_from("<64I", raw, S_BAD * 4)
    else:
        bad_words = struct.unpack_from("<%dI" % max(0, 128 - S_BAD), raw, S_BAD * 4)
    nbad = w[S_NBAD]
    bad_list = list(bad_words[:min(nbad, len(bad_words))])
    obs = {}
    for i, p in enumerate(PARTS):
        off = S_BASE + i * 10
        plen, pnbad = w[off], w[off + 1]
        psha_words = w[off + 2:off + 10]
        if plen:
            obs[p] = (plen, _le_sha_hex(psha_words) if any(psha_words) else None, pnbad)
    matched = None
    if all(p in obs and obs[p][1] for p in PARTS):
        for ver, e in CATALOGUE.items():
            if all(obs[p][0] == e[p][0] and obs[p][1] == e[p][1] for p in PARTS):
                matched = ver
                break
    cycles = {}
    for i, name in enumerate(("init", "gate", "image", "scan", "write", "final", "done", "failed")):
        lo, hi = w[S_CYCLES + i * 2], w[S_CYCLES + i * 2 + 1]
        val = lo | (hi << 32)
        if val:
            cycles[name] = val
    nand_id = w[S_NAND_ID]
    return {
        "magic": w[S_MAGIC],
        "version": w[S_VERSION],
        "state": w[S_STATE],
        "error": w[S_ERROR],
        "detail": w[S_DETAIL],
        "steps": w[S_STEPS],
        "erase_started": w[S_ERASED] != 0,
        "nand_id": nand_id,
        "nand_name": NAND_CHIPS.get(nand_id),
        "a0": w[S_A0],
        "b0": w[S_B0],
        "done": w[S_DONE],
        "written": w[S_WRITTEN],
        "skipped": w[S_SKIPPED],
        "retried": w[S_RETRIED],
        "ecc_fixed": w[S_ECC_FIXED],
        "bad_found": nbad,
        "bad_list": bad_list,
        "img_sha": _le_sha_hex(w[S_IMG_SHA:S_IMG_SHA + 8]),
        "final_sha": _le_sha_hex(w[S_FINAL_SHA:S_FINAL_SHA + 8]),
        "ecc_uncorrected": w[S_ECC_UNCOR],
        "ecc_bad_page": None if w[S_ECC_UNCOR] == 0 else w[S_ECC_UNCOR_PG],
        "variant": w[S_VARIANT],
        "observed": obs,
        "matched_base": matched,
        "cycles": cycles,
    }


def refusal_message_v2(status, target_ver):
    """Plain words for a refused v7 flash (nothing was written)."""
    want = CATALOGUE[target_ver]["name"]
    have = status.get("matched_base")
    err = status.get("error")
    detail = status.get("detail", 0)
    if err in (E_BASE_MISMATCH, E_BASE_ECC):
        if have:
            return ("Nothing was written. This Disc is running %s, but the selected image is built for %s. "
                    "A diskOS install only replaces the main system; the kernel and recovery come from FiiO's full update."
                    % (CATALOGUE[have]["name"], want))
        return ("Nothing was written. This Disc's kernel/recovery are not a FiiO release this installer knows, "
                "so it cannot confirm the image fits.")
    if err == E_NAND_ID:
        return (f"Nothing was written. Unsupported SPI-NAND chip (ID 0x{detail & 0xffff:04x}, "
                f"no-addr 0x{(detail >> 16) & 0xffff:04x}).")
    if err == E_POWERON_STATE:
        return "Nothing was written. Unplug the Disc, turn it fully off, enter boot mode again and retry."
    if err == E_IMAGE_SHA:
        return "Nothing was written. The image arrived corrupted over USB (SHA-256 mismatch); try another cable or port."
    if err == E_BASE_HEADER:
        part_name = PARTS[detail] if detail < len(PARTS) else f"base partition {detail}"
        return f"Nothing was written. {part_name} on the Disc does not have a valid header."
    return f"Nothing was written (writer error {err}, detail 0x{detail:x})."
