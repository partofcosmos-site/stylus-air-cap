#!/usr/bin/env python3
"""S-Pen Phantom — Beacon Key Provisioning CLI Tool.

Zero-dependency Python 3 utility for formatting and verifying:
  1. Apple Find My / OpenHaystack 28-byte P-224 keys -> CMD_SET_FINDMY_KEY (0x05),
     derived 6-byte static random BLE MAC (key[0] | 0xC0), and 31-byte 0x004C AD frame.
  2. Google Find Hub / FMDN 20-byte SECP160R1 EIDs + hashed flags -> CMD_SET_FHN_EID (0x06)
     and 29-byte 0xFEAA Service Data AD frame (0x40 normal / 0x41 UTP).
  3. Copy-pasteable hex exports for tools/spen_phantom_verify.html (Web-BLE)
     and the Android Companion App.

SPDX-License-Identifier: Apache-2.0
"""

from __future__ import annotations

import argparse
import base64
import json
import secrets
import sys
from typing import Tuple

# Vendor GATT CONTROL_RX opcodes (matching firmware/src/ble_multi_adv.c & gatt_vendor.c)
CMD_SET_FINDMY_KEY = 0x05
CMD_SET_FHN_EID = 0x06

# Protocol sizes
FINDMY_KEY_LEN = 28
FINDMY_ADV_LEN = 31
FINDMY_GATT_CMD_LEN = 1 + FINDMY_KEY_LEN  # 29 bytes

FHN_EID_LEN = 20
FHN_ADV_LEN = 29
FHN_GATT_CMD_LEN = 1 + FHN_EID_LEN + 1  # 22 bytes

# BLE AD constants
AD_TYPE_FLAGS = 0x01
AD_FLAGS_LE_GENERAL_NO_BREDR = 0x06
AD_TYPE_SVC_DATA_16 = 0x16
AD_TYPE_MFG_SPECIFIC = 0xFF

APPLE_COMPANY_ID_LE = b"\x4c\x00"
APPLE_OF_TYPE = 0x12
APPLE_OF_PAYLOAD_LEN = 0x19

FHN_SVC_UUID_LE = b"\xaa\xfe"
FHN_FRAME_NORMAL = 0x40
FHN_FRAME_UTP = 0x41


def parse_key_bytes(raw: str, expected_len: int, label: str) -> bytes:
    """Parse hex (optionally prefixed/colon/space-separated) or Base64 into exact bytes."""
    cleaned = raw.strip()
    if cleaned.lower().startswith("0x"):
        cleaned = cleaned[2:]
    hex_candidate = cleaned.replace(":", "").replace(" ", "").replace("-", "")

    if len(hex_candidate) == expected_len * 2:
        try:
            data = bytes.fromhex(hex_candidate)
            if len(data) == expected_len:
                return data
        except ValueError:
            pass

    # Fallback: Base64 (standard or URL-safe, as exported by OpenHaystack / FindMy.py)
    for decoder in (base64.b64decode, base64.urlsafe_b64decode):
        try:
            padded = cleaned + "=" * ((4 - len(cleaned) % 4) % 4)
            data = decoder(padded)
            if len(data) == expected_len:
                return data
        except Exception:
            continue

    raise ValueError(
        f"Invalid {label}: expected {expected_len} bytes ({expected_len * 2} hex chars or Base64), "
        f"got {raw!r}"
    )


def parse_u8(raw: str) -> int:
    """Parse an 8-bit unsigned integer from decimal or 0x-prefixed hex."""
    val = int(raw, 0)
    if not (0 <= val <= 0xFF):
        raise ValueError(f"Byte value out of range (0..255): {raw!r}")
    return val


def derive_findmy_mac(key: bytes) -> Tuple[bytes, str]:
    """Derive 6-byte Random Static BLE MAC (MSB-first) from 28-byte P-224 public key."""
    if len(key) != FINDMY_KEY_LEN:
        raise ValueError(f"Find My key must be {FINDMY_KEY_LEN} bytes, got {len(key)}")
    mac = bytes([key[0] | 0xC0]) + key[1:6]
    mac_str = ":".join(f"{b:02X}" for b in mac)
    return mac, mac_str


def build_findmy_adv_frame(key: bytes, status: int = 0x00, hint: int = 0x00) -> bytes:
    """Construct exact 31-byte Apple Offline Finding BLE Manufacturer Specific Data AD."""
    if len(key) != FINDMY_KEY_LEN:
        raise ValueError(f"Find My key must be {FINDMY_KEY_LEN} bytes, got {len(key)}")
    if not (0 <= status <= 0xFF and 0 <= hint <= 0xFF):
        raise ValueError("status and hint must be uint8")

    mfg_body = (
        APPLE_COMPANY_ID_LE
        + bytes([APPLE_OF_TYPE, APPLE_OF_PAYLOAD_LEN, status])
        + key[6:28]
        + bytes([(key[0] >> 6) & 0x03, hint])
    )
    frame = bytes([1 + len(mfg_body), AD_TYPE_MFG_SPECIFIC]) + mfg_body
    assert len(frame) == FINDMY_ADV_LEN
    return frame


def reconstruct_findmy_key(mac_msb: bytes, adv_frame: bytes) -> bytes:
    """Reconstruct full 28-byte P-224 key from 6-byte BLE MAC and 31-byte AD frame."""
    if len(mac_msb) != 6:
        raise ValueError(f"MAC must be 6 bytes, got {len(mac_msb)}")
    if (mac_msb[0] & 0xC0) != 0xC0:
        raise ValueError("MAC is not a valid Random Static Address (top 2 bits must be 11)")
    if len(adv_frame) != FINDMY_ADV_LEN:
        raise ValueError(f"Find My AD frame must be {FINDMY_ADV_LEN} bytes, got {len(adv_frame)}")
    if adv_frame[0:6] != b"\x1e\xff\x4c\x00\x12\x19":
        raise ValueError(f"Invalid Apple Offline Finding header: {adv_frame[0:6].hex()}")

    msb2 = (adv_frame[29] & 0x03) << 6
    byte0 = (mac_msb[0] & 0x3F) | msb2
    return bytes([byte0]) + mac_msb[1:6] + adv_frame[7:29]


def build_findmy_gatt_cmd(key: bytes) -> bytes:
    """Build CMD_SET_FINDMY_KEY (0x05) Vendor GATT CONTROL_RX payload (29 bytes)."""
    if len(key) != FINDMY_KEY_LEN:
        raise ValueError(f"Find My key must be {FINDMY_KEY_LEN} bytes, got {len(key)}")
    return bytes([CMD_SET_FINDMY_KEY]) + key


def build_fhn_adv_frame(eid: bytes, flags: int = 0x00, utp: bool = False) -> bytes:
    """Construct exact 29-byte Google Find Hub / FMDN legacy BLE AD (Flags + 0xFEAA)."""
    if len(eid) != FHN_EID_LEN:
        raise ValueError(f"FHN EID must be {FHN_EID_LEN} bytes, got {len(eid)}")
    if not (0 <= flags <= 0xFF):
        raise ValueError("flags must be uint8")

    frame_type = FHN_FRAME_UTP if utp else FHN_FRAME_NORMAL
    ad_flags = bytes([0x02, AD_TYPE_FLAGS, AD_FLAGS_LE_GENERAL_NO_BREDR])
    svc_body = FHN_SVC_UUID_LE + bytes([frame_type]) + eid + bytes([flags])
    ad_svc = bytes([1 + len(svc_body), AD_TYPE_SVC_DATA_16]) + svc_body
    frame = ad_flags + ad_svc
    assert len(frame) == FHN_ADV_LEN
    return frame


def parse_fhn_adv_frame(adv_frame: bytes) -> Tuple[int, bytes, int]:
    """Parse 29-byte Google FHN legacy AD frame -> (frame_type, 20-byte eid, hashed_flags)."""
    if len(adv_frame) != FHN_ADV_LEN:
        raise ValueError(f"FHN AD frame must be {FHN_ADV_LEN} bytes, got {len(adv_frame)}")
    if adv_frame[0:3] != b"\x02\x01\x06":
        raise ValueError(f"Invalid BLE Flags prefix: {adv_frame[0:3].hex()}")
    if adv_frame[3:7] != b"\x19\x16\xaa\xfe":
        raise ValueError(f"Invalid FHN 0xFEAA Service Data header: {adv_frame[3:7].hex()}")
    frame_type = adv_frame[7]
    if frame_type not in (FHN_FRAME_NORMAL, FHN_FRAME_UTP):
        raise ValueError(f"Unexpected FHN frame type: 0x{frame_type:02X}")
    eid = adv_frame[8:28]
    hashed_flags = adv_frame[28]
    return frame_type, eid, hashed_flags


def build_fhn_gatt_cmd(eid: bytes, flags: int = 0x00) -> bytes:
    """Build CMD_SET_FHN_EID (0x06) Vendor GATT CONTROL_RX payload (22 bytes)."""
    if len(eid) != FHN_EID_LEN:
        raise ValueError(f"FHN EID must be {FHN_EID_LEN} bytes, got {len(eid)}")
    if not (0 <= flags <= 0xFF):
        raise ValueError("flags must be uint8")
    return bytes([CMD_SET_FHN_EID]) + eid + bytes([flags])


def run_self_test() -> int:
    """Run deterministic self-tests verifying packet framing, MAC masking, and round-trips."""
    tests_run = 0

    # 1. Apple Find My round-trip across all four top-2-bit MSB combinations (00, 01, 10, 11)
    for msb_bits in (0x00, 0x40, 0x80, 0xC0):
        raw_key = bytes([msb_bits | 0x15]) + bytes(range(1, 28))
        gatt_cmd = build_findmy_gatt_cmd(raw_key)
        assert len(gatt_cmd) == FINDMY_GATT_CMD_LEN == 29
        assert gatt_cmd[0] == CMD_SET_FINDMY_KEY
        assert gatt_cmd[1:] == raw_key

        mac_msb, mac_str = derive_findmy_mac(raw_key)
        assert len(mac_msb) == 6
        assert (mac_msb[0] & 0xC0) == 0xC0, "Random static MAC top 2 bits must be 0b11"
        assert mac_msb[0] == (raw_key[0] | 0xC0)
        assert mac_msb[1:6] == raw_key[1:6]
        assert len(mac_str) == 17

        adv = build_findmy_adv_frame(raw_key, status=0x10, hint=0x00)
        assert len(adv) == FINDMY_ADV_LEN == 31
        assert adv[0:6] == b"\x1e\xff\x4c\x00\x12\x19"
        assert adv[6] == 0x10
        assert adv[7:29] == raw_key[6:28]
        assert adv[29] == (msb_bits >> 6)
        assert adv[30] == 0x00

        recovered = reconstruct_findmy_key(mac_msb, adv)
        assert recovered == raw_key, f"Round-trip mismatch for msb=0x{msb_bits:02X}"
        tests_run += 1

    # 2. Hex and Base64 input parsing for Find My keys
    sample_key = secrets.token_bytes(FINDMY_KEY_LEN)
    assert parse_key_bytes(sample_key.hex(), FINDMY_KEY_LEN, "hex") == sample_key
    assert parse_key_bytes(
        base64.b64encode(sample_key).decode("ascii"), FINDMY_KEY_LEN, "b64"
    ) == sample_key
    tests_run += 1

    # 3. Google Find Hub / FMDN normal (0x40) and UTP (0x41) framing & round-trip
    for utp_flag, expected_ft in ((False, 0x40), (True, 0x41)):
        sample_eid = bytes(range(0xA0, 0xA0 + FHN_EID_LEN))
        hashed_flags = 0xA5 if utp_flag else 0x25

        fhn_cmd = build_fhn_gatt_cmd(sample_eid, hashed_flags)
        assert len(fhn_cmd) == FHN_GATT_CMD_LEN == 22
        assert fhn_cmd[0] == CMD_SET_FHN_EID
        assert fhn_cmd[1:21] == sample_eid
        assert fhn_cmd[21] == hashed_flags

        fhn_adv = build_fhn_adv_frame(sample_eid, flags=hashed_flags, utp=utp_flag)
        assert len(fhn_adv) == FHN_ADV_LEN == 29
        assert fhn_adv[0:3] == b"\x02\x01\x06"
        assert fhn_adv[3:7] == b"\x19\x16\xaa\xfe"
        assert fhn_adv[7] == expected_ft

        parsed_ft, parsed_eid, parsed_flags = parse_fhn_adv_frame(fhn_adv)
        assert parsed_ft == expected_ft
        assert parsed_eid == sample_eid
        assert parsed_flags == hashed_flags
        tests_run += 1

    # 4. Zero-key / clear-beacon command formatting
    clear_fm = build_findmy_gatt_cmd(bytes(FINDMY_KEY_LEN))
    clear_fhn = build_fhn_gatt_cmd(bytes(FHN_EID_LEN), 0x00)
    assert len(clear_fm) == 29 and clear_fm[0] == 0x05 and all(b == 0 for b in clear_fm[1:])
    assert len(clear_fhn) == 22 and clear_fhn[0] == 0x06 and all(b == 0 for b in clear_fhn[1:])
    tests_run += 1

    print(f"[PASS] provision_keys.py self-test: {tests_run}/{tests_run} checks passed.")
    print("  - Apple Find My: 29B GATT (0x05), 6B MAC (|0xC0), 31B 0x004C AD, 4/4 MSB round-trips OK")
    print("  - Google FHN:    22B GATT (0x06), 29B 0xFEAA AD (0x40 & 0x41), round-trips OK")
    print("  - Key parsers:   Hex, Base64, and zero-clear commands OK")
    return 0


def cmd_findmy(args: argparse.Namespace) -> int:
    if args.generate:
        key = secrets.token_bytes(FINDMY_KEY_LEN)
    elif args.clear:
        key = bytes(FINDMY_KEY_LEN)
    else:
        key = parse_key_bytes(args.key, FINDMY_KEY_LEN, "Find My P-224 public key")

    status = parse_u8(args.status)
    gatt_cmd = build_findmy_gatt_cmd(key)
    mac_msb, mac_str = derive_findmy_mac(key)
    adv_frame = build_findmy_adv_frame(key, status=status)

    result = {
        "protocol": "apple_findmy",
        "key_hex": key.hex(),
        "key_base64": base64.b64encode(key).decode("ascii"),
        "ble_mac_msb": mac_str,
        "ble_mac_zephyr_le": mac_msb[::-1].hex(),
        "adv_frame_31b_hex": adv_frame.hex(),
        "gatt_control_rx_hex": gatt_cmd.hex(),
        "gatt_control_rx_len": len(gatt_cmd),
    }

    if args.json:
        print(json.dumps(result, indent=2))
    else:
        print("=== Apple Find My / OpenHaystack Provisioning ===")
        print(f"Public Key (28 B hex)   : {result['key_hex']}")
        print(f"Public Key (Base64)     : {result['key_base64']}")
        print(f"Derived Static MAC      : {result['ble_mac_msb']} (Zephyr LE: {result['ble_mac_zephyr_le']})")
        print(f"31 B 0x004C AD Frame    : {result['adv_frame_31b_hex']}")
        print(f"Web-BLE / App CMD (29 B): {result['gatt_control_rx_hex']}")
    return 0


def cmd_fhn(args: argparse.Namespace) -> int:
    if args.generate:
        eid = secrets.token_bytes(FHN_EID_LEN)
    elif args.clear:
        eid = bytes(FHN_EID_LEN)
    else:
        eid = parse_key_bytes(args.eid, FHN_EID_LEN, "Google FHN 20-byte EID")

    flags = parse_u8(args.flags)
    gatt_cmd = build_fhn_gatt_cmd(eid, flags)
    adv_frame = build_fhn_adv_frame(eid, flags=flags, utp=args.utp)

    result = {
        "protocol": "google_fhn",
        "eid_hex": eid.hex(),
        "hashed_flags_hex": f"0x{flags:02x}",
        "frame_type_hex": f"0x{(FHN_FRAME_UTP if args.utp else FHN_FRAME_NORMAL):02x}",
        "adv_frame_29b_hex": adv_frame.hex(),
        "gatt_control_rx_hex": gatt_cmd.hex(),
        "gatt_control_rx_len": len(gatt_cmd),
    }

    if args.json:
        print(json.dumps(result, indent=2))
    else:
        print("=== Google Find Hub / FMDN Provisioning ===")
        print(f"SECP160R1 EID (20 B)    : {result['eid_hex']}")
        print(f"Hashed Flags / Type     : {result['hashed_flags_hex']} / {result['frame_type_hex']}")
        print(f"29 B 0xFEAA AD Frame    : {result['adv_frame_29b_hex']}")
        print(f"Web-BLE / App CMD (22 B): {result['gatt_control_rx_hex']}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="provision_keys.py",
        description="Format & verify S-Pen Phantom Apple Find My and Google FHN provisioning packets.",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run built-in protocol framing, MAC bitmasking, and round-trip verification tests.",
    )
    sub = parser.add_subparsers(dest="command")

    p_fm = sub.add_parser("findmy", help="Format/generate 28-byte Apple Find My key (CMD 0x05).")
    fm_grp = p_fm.add_mutually_exclusive_group(required=True)
    fm_grp.add_argument("--key", help="28-byte P-224 public key (hex or Base64).")
    fm_grp.add_argument("--generate", action="store_true", help="Generate random 28-byte test key.")
    fm_grp.add_argument("--clear", action="store_true", help="Emit all-zero key to disable Set 1.")
    p_fm.add_argument("--status", default="0x00", help="Offline Finding status byte (default: 0x00).")
    p_fm.add_argument("--json", action="store_true", help="Emit JSON output.")
    p_fm.set_defaults(func=cmd_findmy)

    p_fhn = sub.add_parser("fhn", help="Format/generate 20-byte Google FHN EID (CMD 0x06).")
    fhn_grp = p_fhn.add_mutually_exclusive_group(required=True)
    fhn_grp.add_argument("--eid", help="20-byte SECP160R1 EID (hex or Base64).")
    fhn_grp.add_argument("--generate", action="store_true", help="Generate random 20-byte test EID.")
    fhn_grp.add_argument("--clear", action="store_true", help="Emit all-zero EID to disable Set 2.")
    p_fhn.add_argument("--flags", default="0x00", help="1-byte Hashed Flags (default: 0x00).")
    p_fhn.add_argument("--utp", action="store_true", help="Preview 0x41 UTP frame instead of 0x40.")
    p_fhn.add_argument("--json", action="store_true", help="Emit JSON output.")
    p_fhn.set_defaults(func=cmd_fhn)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    if args.self_test:
        return run_self_test()
    if not hasattr(args, "func"):
        parser.print_help()
        return 1
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
