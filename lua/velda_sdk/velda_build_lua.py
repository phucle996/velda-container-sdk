#!/usr/bin/env python3
import argparse
import os
import struct

MAGIC = b"VLDLUA01"
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
DEFAULT_RUNTIME = os.path.abspath(os.path.join(SCRIPT_DIR, "..", "runtime", "velda-lua-runtime.wasm"))
SDK_PATH = os.path.join(SCRIPT_DIR, "velda.lua")


def read_uleb(buf: bytes, off: int):
    res, shift, pos = 0, 0, off
    while True:
        b = buf[pos]; pos += 1
        res |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            return res, pos
        shift += 7


def write_uleb(val: int) -> bytes:
    out, v = bytearray(), val & 0xFFFFFFFF
    while True:
        b = v & 0x7F; v >>= 7
        if v: b |= 0x80
        out.append(b)
        if not v: break
    return bytes(out)


def write_sleb(val: int) -> bytes:
    out, v = bytearray(), val
    while True:
        b = v & 0x7F; v >>= 7
        if (v == 0 and (b & 0x40) == 0) or (v == -1 and (b & 0x40) != 0):
            out.append(b); break
        out.append(b | 0x80)
    return bytes(out)


def encode_section(sec_id: int, payload: bytes) -> bytes:
    return bytes([sec_id]) + write_uleb(len(payload)) + payload


def encode_velda_meta(hm: int, bm: int, hmax: int, bmax: int) -> bytes:
    name = b"velda_meta"
    payload = struct.pack("<4sBBBBII", b"VLDM", 1, hm, bm, 0, hmax, bmax)
    return encode_section(0, write_uleb(len(name)) + name + payload)


def inject_script(wasm_bytes: bytes, script_bytes: bytes, meta_section: bytes | None) -> bytes:
    sections, pos = [], 8
    while pos < len(wasm_bytes):
        sec_id = wasm_bytes[pos]; pos += 1
        sec_len, next_pos = read_uleb(wasm_bytes, pos)
        sections.append([sec_id, bytearray(wasm_bytes[next_pos : next_pos + sec_len])])
        pos = next_pos + sec_len

    data_sec = next(s for s in sections if s[0] == 11)
    magic_idx = data_sec[1].find(MAGIC)
    if magic_idx < 0:
        raise RuntimeError("Wasm runtime missing VLDLUA01 script slot")
    script_ptr, script_cap = struct.unpack_from("<II", data_sec[1], magic_idx + 8)
    if len(script_bytes) + 1 > script_cap:
        raise RuntimeError(f"Lua script ({len(script_bytes)}B) exceeds capacity ({script_cap - 1}B)")
    struct.pack_into("<I", data_sec[1], magic_idx + 16, len(script_bytes))

    seg_count, rest_off = read_uleb(data_sec[1], 0)
    seg_bytes = script_bytes + b"\x00"
    new_seg = b"\x00\x41" + write_sleb(script_ptr) + b"\x0b" + write_uleb(len(seg_bytes)) + seg_bytes
    data_sec[1] = bytearray(write_uleb(seg_count + 1) + bytes(data_sec[1][rest_off:]) + new_seg)

    dc_sec = next((s for s in sections if s[0] == 12), None)
    if dc_sec is not None:
        dc, _ = read_uleb(dc_sec[1], 0)
        dc_sec[1] = bytearray(write_uleb(dc + 1))

    out = [wasm_bytes[:8]] + [encode_section(sid, bytes(sp)) for sid, sp in sections]
    if meta_section:
        out.append(meta_section)
    return b"".join(out)


def main():
    p = argparse.ArgumentParser(description="Build a Lua 5.4 Velda Container / Custom Script to .wasm")
    p.add_argument("entry")
    p.add_argument("-o", "--out", required=True)
    p.add_argument("--runtime", default=DEFAULT_RUNTIME)
    p.add_argument("--script", action="store_true")
    p.add_argument("--headers", default="ref_mut", choices=["none", "ref", "ref_mut", "clone", "clone_mut"])
    p.add_argument("--body", default="none", choices=["none", "clone", "clone_mut"])
    args = p.parse_args()

    combined = open(SDK_PATH, "rb").read() + b"\n" + open(args.entry, "rb").read()
    meta = None
    if args.script:
        hm = {"none": 0, "ref": 1, "ref_mut": 2, "clone": 3, "clone_mut": 4}[args.headers]
        bm = {"none": 0, "clone": 1, "clone_mut": 2}[args.body]
        meta = encode_velda_meta(hm, bm, 8192 if hm >= 3 else 0, 65536 if bm >= 1 else 0)

    final_wasm = inject_script(open(args.runtime, "rb").read(), combined, meta)
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    open(args.out, "wb").write(final_wasm)
    print(f"[velda-build-lua] {args.entry} -> {args.out} (wasm={len(final_wasm)}B)")


if __name__ == "__main__":
    main()
