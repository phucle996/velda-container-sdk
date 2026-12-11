#!/usr/bin/env node
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { build as esbuild } from "esbuild";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const DEFAULT_RUNTIME = path.resolve(__dirname, "../../runtime/velda-js-runtime.wasm");
const MAGIC = Buffer.from("VLDJS001", "ascii");

function readUleb(buf, off) {
  let res = 0;
  let shift = 0;
  let pos = off;
  while (true) {
    const b = buf[pos++];
    res |= (b & 0x7f) << shift;
    if ((b & 0x80) === 0) return [res >>> 0, pos];
    shift += 7;
  }
}

function writeUleb(val) {
  const out = [];
  let v = val >>> 0;
  do {
    let b = v & 0x7f;
    v >>>= 7;
    if (v !== 0) b |= 0x80;
    out.push(b);
  } while (v !== 0);
  return Buffer.from(out);
}

function writeSleb(val) {
  const out = [];
  let v = val | 0;
  while (true) {
    const b = v & 0x7f;
    v >>= 7;
    if ((v === 0 && (b & 0x40) === 0) || (v === -1 && (b & 0x40) !== 0)) {
      out.push(b);
      break;
    }
    out.push(b | 0x80);
  }
  return Buffer.from(out);
}

function encodeSection(id, payload) {
  return Buffer.concat([Buffer.from([id]), writeUleb(payload.length), payload]);
}

function encodeVeldaMetaSection(headerMode, bodyMode, headerMax, bodyMax) {
  const name = Buffer.from("velda_meta", "ascii");
  const payload = Buffer.alloc(16);
  payload.write("VLDM", 0, "ascii");
  payload.writeUInt8(1, 4);
  payload.writeUInt8(headerMode, 5);
  payload.writeUInt8(bodyMode, 6);
  payload.writeUInt8(0, 7);
  payload.writeUInt32LE(headerMax, 8);
  payload.writeUInt32LE(bodyMax, 12);
  return encodeSection(0, Buffer.concat([writeUleb(name.length), name, payload]));
}

function injectScriptIntoWasm(wasmBuf, scriptBytes, metaSection) {
  if (wasmBuf.subarray(0, 4).toString("hex") !== "0061736d") {
    throw new Error("Invalid wasm runtime binary");
  }

  // Parse all Wasm sections
  const sections = [];
  let pos = 8;
  while (pos < wasmBuf.length) {
    const id = wasmBuf[pos++];
    const [len, next] = readUleb(wasmBuf, pos);
    sections.push({ id, payload: Buffer.from(wasmBuf.subarray(next, next + len)) });
    pos = next + len;
  }

  // Locate data section (id=11), patch VLDJS001 slot length, and append active data segment
  const dataSec = sections.find((s) => s.id === 11);
  if (!dataSec) throw new Error("Wasm runtime missing data section");

  const magicIdx = dataSec.payload.indexOf(MAGIC);
  if (magicIdx < 0) throw new Error("Wasm runtime missing VLDJS001 script slot");

  const scriptPtr = dataSec.payload.readUInt32LE(magicIdx + 8);
  const scriptCap = dataSec.payload.readUInt32LE(magicIdx + 12);
  if (scriptBytes.length + 1 > scriptCap) {
    throw new Error(`Bundled JS (${scriptBytes.length} bytes) exceeds runtime slot capacity (${scriptCap - 1} bytes)`);
  }
  dataSec.payload.writeUInt32LE(scriptBytes.length, magicIdx + 16);

  // Append active data segment: [flags=0x00] [i32.const scriptPtr] [end=0x0b] [len] [bytes + \0]
  const [segCount, restOff] = readUleb(dataSec.payload, 0);
  const segBytes = Buffer.concat([scriptBytes, Buffer.from([0])]);
  const newSeg = Buffer.concat([
    Buffer.from([0x00, 0x41]),
    writeSleb(scriptPtr),
    Buffer.from([0x0b]),
    writeUleb(segBytes.length),
    segBytes,
  ]);
  dataSec.payload = Buffer.concat([
    writeUleb(segCount + 1),
    dataSec.payload.subarray(restOff),
    newSeg,
  ]);

  // Update DataCount section (id=12) if present
  const dcSec = sections.find((s) => s.id === 12);
  if (dcSec) {
    const [dc] = readUleb(dcSec.payload, 0);
    dcSec.payload = writeUleb(dc + 1);
  }

  const outParts = [wasmBuf.subarray(0, 8)];
  for (const s of sections) {
    outParts.push(encodeSection(s.id, s.payload));
  }
  if (metaSection) outParts.push(metaSection);
  return Buffer.concat(outParts);
}

async function main() {
  const args = process.argv.slice(2);
  let entry = "";
  let outFile = "";
  let runtimePath = DEFAULT_RUNTIME;
  let scriptMode = false;
  let headersMode = "ref_mut";
  let bodyMode = "none";

  for (let i = 0; i < args.length; i++) {
    const a = args[i];
    if (a === "-o" || a === "--out") outFile = args[++i];
    else if (a === "--runtime") runtimePath = args[++i];
    else if (a === "--script") scriptMode = true;
    else if (a.startsWith("--headers=")) headersMode = a.split("=")[1];
    else if (a.startsWith("--body=")) bodyMode = a.split("=")[1];
    else if (!entry) entry = a;
  }

  if (!entry || !outFile) {
    console.error("Usage: velda-build-js <entry.ts|js> -o <out.wasm> [--script --headers=ref_mut --body=none]");
    process.exit(2);
  }

  const sdkEntry = path.resolve(__dirname, "../src/index.ts");
  const result = await esbuild({
    entryPoints: [path.resolve(entry)],
    bundle: true,
    write: false,
    format: "iife",
    target: "es2022",
    minify: true,
    alias: { "@velda/sdk": sdkEntry },
  });

  const bundleBytes = Buffer.from(result.outputFiles[0].contents);
  const runtimeBytes = fs.readFileSync(runtimePath);

  let metaSection = null;
  if (scriptMode) {
    const hmMap = { none: 0, ref: 1, ref_mut: 2, clone: 3, clone_mut: 4 };
    const bmMap = { none: 0, clone: 1, clone_mut: 2 };
    const hm = hmMap[headersMode] ?? 2;
    const bm = bmMap[bodyMode] ?? 0;
    const hmax = hm >= 3 ? 8192 : 0;
    const bmax = bm >= 1 ? 65536 : 0;
    metaSection = encodeVeldaMetaSection(hm, bm, hmax, bmax);
  }

  const finalWasm = injectScriptIntoWasm(runtimeBytes, bundleBytes, metaSection);
  fs.mkdirSync(path.dirname(path.resolve(outFile)), { recursive: true });
  fs.writeFileSync(outFile, finalWasm);
  console.log(`[velda-build-js] ${entry} -> ${outFile} (js=${bundleBytes.length}B, wasm=${finalWasm.length}B)`);
}

main().catch((e) => {
  console.error(e);
  process.exit(1);
});
