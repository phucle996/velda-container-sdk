#!/usr/bin/env python3
"""Appends a 16-byte ABI v1 `velda_meta` custom section to a compiled .wasm file."""
import argparse
import struct


def write_uleb(val: int) -> bytes:
    out = bytearray()
    v = val & 0xFFFFFFFF
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            b |= 0x80
        out.append(b)
        if not v:
            break
    return bytes(out)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("wasm", help="Path to .wasm file to patch in place")
    p.add_argument("--headers", default="ref_mut", choices=["none", "ref", "ref_mut", "clone", "clone_mut"])
    p.add_argument("--body", default="none", choices=["none", "clone", "clone_mut"])
    args = p.parse_args()

    hm = {"none": 0, "ref": 1, "ref_mut": 2, "clone": 3, "clone_mut": 4}[args.headers]
    bm = {"none": 0, "clone": 1, "clone_mut": 2}[args.body]
    hmax = 8192 if hm >= 3 else 0
    bmax = 65536 if bm >= 1 else 0

    name = b"velda_meta"
    meta_payload = struct.pack("<4sBBBBII", b"VLDM", 1, hm, bm, 0, hmax, bmax)
    sec_payload = write_uleb(len(name)) + name + meta_payload
    custom_sec = b"\x00" + write_uleb(len(sec_payload)) + sec_payload

    raw = open(args.wasm, "rb").read()
    if raw[:4] != b"\x00asm":
        raise SystemExit(f"error: {args.wasm} is not a valid wasm file")
    with open(args.wasm, "wb") as f:
        f.write(raw + custom_sec)


if __name__ == "__main__":
    main()
