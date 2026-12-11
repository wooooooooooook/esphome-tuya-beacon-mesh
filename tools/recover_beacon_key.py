#!/usr/bin/env python3
"""Recover Tuya Beacon Mesh P2 beaconKey and node_id from captured ON/OFF advertisements."""
import argparse
import struct
import sys


def crc8_smbus(data: bytes) -> int:
    c = 0
    for b in data:
        c ^= b
        for _ in range(8):
            c = ((c << 1) ^ 0x07) & 0xFF if (c & 0x80) else (c << 1) & 0xFF
    return c


def xxtea_encrypt(data: bytes, key: bytes) -> bytes:
    v = list(struct.unpack(">4I", data))
    k = struct.unpack(">4I", key)
    s, z = 0, v[3]
    for _ in range(19):
        s = (s + 0x9E3779B9) & 0xFFFFFFFF
        e = (s >> 2) & 3
        for p in range(4):
            y = v[(p + 1) % 4]
            mx = (((z >> 5) ^ (y << 2)) + ((y >> 3) ^ (z << 4))) ^ ((s ^ y) + (k[(p & 3) ^ e] ^ z))
            z = v[p] = (v[p] + mx) & 0xFFFFFFFF
    return struct.pack(">4I", *v)


def extract_p2_frame(raw_hex: str) -> bytes:
    raw = bytes.fromhex(raw_hex.replace(" ", "").replace(":", ""))
    if len(raw) == 26:
        return raw
    if len(raw) == 31 and raw[3] == 0x1B and raw[4] == 0x03:
        return raw[5:31]
    raise ValueError(f"Expected 26-byte P2 frame or 31-byte BLE adv, got {len(raw)} bytes")


def main() -> int:
    ap = argparse.ArgumentParser(description="Recover Tuya Beacon Mesh P2 beaconKey from ON/OFF frames.")
    ap.add_argument("--local-key", required=True, help="16-char ASCII or 32-char hex device localKey")
    ap.add_argument("--on-frame", required=True, help="31-byte BLE adv hex (or 26-byte P2 frame) for ON")
    ap.add_argument("--off-frame", required=True, help="31-byte BLE adv hex (or 26-byte P2 frame) for OFF")
    args = ap.parse_args()

    lk = args.local_key.encode() if len(args.local_key) == 16 else bytes.fromhex(args.local_key)
    if len(lk) != 16:
        raise ValueError("local-key must be 16 ASCII chars or 32 hex chars")

    f_on = extract_p2_frame(args.on_frame)
    f_off = extract_p2_frame(args.off_frame)

    on_plain = bytes([0x01, 0x11, 0x01]).ljust(16, b"\0")
    off_plain = bytes([0x01, 0x11, 0x00]).ljust(16, b"\0")

    c_on = xxtea_encrypt(on_plain, lk)
    c_off = xxtea_encrypt(off_plain, lk)

    bk_on = bytes(a ^ b for a, b in zip(c_on, f_on[9:25]))
    bk_off = bytes(a ^ b for a, b in zip(c_off, f_off[9:25]))

    if bk_on != bk_off:
        print("ERROR: beaconKey recovered from ON and OFF frames do NOT match!", file=sys.stderr)
        print("  ON  :", bk_on.hex(), file=sys.stderr)
        print("  OFF :", bk_off.hex(), file=sys.stderr)
        return 1

    chk_on = crc8_smbus(bytes([f_on[0] & 0xFC]) + f_on[1:9] + c_on)
    chk_off = crc8_smbus(bytes([f_off[0] & 0xFC]) + f_off[1:9] + c_off)
    if chk_on != f_on[25] or chk_off != f_off[25]:
        print("ERROR: Frame CRC-8 verification failed!", file=sys.stderr)
        return 1

    dst = int.from_bytes(f_on[3:5], "big")
    seq_max = max(int.from_bytes(f_on[5:7], "big"), int.from_bytes(f_off[5:7], "big"))
    print("OK! Verified ON and OFF frames match.")
    print(f"  node_id          : 0x{dst:04X}")
    print(f"  beacon_key       : {bk_on.hex()}")
    print(f"  last_phone_seq   : 0x{seq_max:04X} ({seq_max})")
    print(f"  suggested_init   : 0x{(seq_max + 16) & 0xFFFF:04X}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
