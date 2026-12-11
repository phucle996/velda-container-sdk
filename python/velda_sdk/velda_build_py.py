#!/usr/bin/env python3
import argparse
import os
import struct
import sys

MAGIC = b"VLDPY001"
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
DEFAULT_RUNTIME = os.path.abspath(os.path.join(SCRIPT_DIR, "..", "runtime", "velda-py-runtime.wasm"))
SDK_PATH = os.path.join(SCRIPT_DIR, "velda.py")


def read_uleb(buf: bytes, off: int):
    res = 0
    shift = 0
    pos = off
    while True:
        b = buf[pos]
        pos += 1
        res |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            return res, pos
        shift += 7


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


def write_sleb(val: int) -> bytes:
    out = bytearray()
    v = val
    while True:
        b = v & 0x7F
        v >>= 7
        if (v == 0 and (b & 0x40) == 0) or (v == -1 and (b & 0x40) != 0):
            out.append(b)
            break
        out.append(b | 0x80)
    return bytes(out)


def encode_section(sec_id: int, payload: bytes) -> bytes:
    return bytes([sec_id]) + write_uleb(len(payload)) + payload


def encode_velda_meta(header_mode: int, body_mode: int, header_max: int, body_max: int) -> bytes:
    name = b"velda_meta"
    payload = struct.pack("<4sBBBBII", b"VLDM", 1, header_mode, body_mode, 0, header_max, body_max)
    return encode_section(0, write_uleb(len(name)) + name + payload)


def inject_script(wasm_bytes: bytes, payload_bytes: bytes, meta_section: bytes | None) -> bytes:
    if wasm_bytes[:4] != b"\x00asm":
        raise RuntimeError("Invalid wasm runtime binary")

    sections = []
    pos = 8
    while pos < len(wasm_bytes):
        sec_id = wasm_bytes[pos]
        pos += 1
        sec_len, next_pos = read_uleb(wasm_bytes, pos)
        sections.append([sec_id, bytearray(wasm_bytes[next_pos : next_pos + sec_len])])
        pos = next_pos + sec_len

    data_sec = next((s for s in sections if s[0] == 11), None)
    if data_sec is None:
        raise RuntimeError("Wasm runtime missing data section")

    magic_idx = data_sec[1].find(MAGIC)
    if magic_idx < 0:
        raise RuntimeError("Wasm runtime missing VLDPY001 script slot")

    script_ptr, script_cap = struct.unpack_from("<II", data_sec[1], magic_idx + 8)
    if len(payload_bytes) + 1 > script_cap:
        raise RuntimeError(f"Bundled Python ({len(payload_bytes)}B) exceeds slot capacity ({script_cap - 1}B)")

    struct.pack_into("<I", data_sec[1], magic_idx + 16, len(payload_bytes))

    seg_count, rest_off = read_uleb(data_sec[1], 0)
    seg_bytes = payload_bytes + b"\x00"
    new_seg = b"\x00\x41" + write_sleb(script_ptr) + b"\x0b" + write_uleb(len(seg_bytes)) + seg_bytes
    data_sec[1] = bytearray(write_uleb(seg_count + 1) + bytes(data_sec[1][rest_off:]) + new_seg)

    dc_sec = next((s for s in sections if s[0] == 12), None)
    if dc_sec is not None:
        dc, _ = read_uleb(dc_sec[1], 0)
        dc_sec[1] = bytearray(write_uleb(dc + 1))

    out = [wasm_bytes[:8]]
    for sec_id, sec_payload in sections:
        out.append(encode_section(sec_id, bytes(sec_payload)))
    if meta_section:
        out.append(meta_section)
    return b"".join(out)


def main():
    p = argparse.ArgumentParser(description="Build a Python Velda Container / Custom Script to .wasm (ABI v1)")
    p.add_argument("entry", help="Path to user Python file (e.g. main.py)")
    p.add_argument("-o", "--out", required=True, help="Output .wasm file path")
    p.add_argument("--runtime", default=DEFAULT_RUNTIME, help="Path to velda-py-runtime.wasm")
    p.add_argument("--script", action="store_true", help="Emit velda_meta custom section for custom_script plugin")
    p.add_argument("--headers", default="ref_mut", choices=["none", "ref", "ref_mut", "clone", "clone_mut"])
    p.add_argument("--body", default="none", choices=["none", "clone", "clone_mut"])
    args = p.parse_args()

    sdk_bytes = open(SDK_PATH, "rb").read()
    user_bytes = open(args.entry, "rb").read()
    # Embed velda.py + NUL + user main.py so velda_py_init loads velda module cleanly first
    combined = sdk_bytes + b"\x00" + user_bytes

    meta = None
    if args.script:
        hm = {"none": 0, "ref": 1, "ref_mut": 2, "clone": 3, "clone_mut": 4}[args.headers]
        bm = {"none": 0, "clone": 1, "clone_mut": 2}[args.body]
        meta = encode_velda_meta(hm, bm, 8192 if hm >= 3 else 0, 65536 if bm >= 1 else 0)

    runtime_bytes = open(args.runtime, "rb").read()
    final_wasm = inject_script(runtime_bytes, combined, meta)
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "wb") as f:
        f.write(final_wasm)
    print(f"[velda-build-py] {args.entry} -> {args.out} (py={len(user_bytes)}B, wasm={len(final_wasm)}B)")


if __name__ == "__main__":
    main()
