// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 PD2EMC
// The installer page's TETRA speech tables (tools/flasher-template.html) on node: read from an archive, put into an image.
// The archive and its numbers are made up here: ETSI's are not in this repository.
// node tests/tetra_web.mjs [ETSI's zip, an image, and what tools/tetra_tables.py makes of the two]
import fs from "fs";
import crypto from "crypto";
import zlib from "zlib";
const html = fs.readFileSync(new URL("../tools/flasher-template.html", import.meta.url), "utf8");
const cut = (a, b) => { const i = html.indexOf(a), k = html.indexOf(b, i); if (i < 0 || k < 0) throw new Error("not in the page: " + a); return html.slice(i, k); };
const code = cut("const unzipBin = ", "$(\"stock\").onchange") + cut("const ETSI = ", "// ---- 1.2 (beta): installing without the keys");
const image = (() => { const w = Buffer.alloc(16); [0x54545443, 1, 8960, 0xFFFFFFFF].forEach((v, k) => w.writeUInt32LE(v, 4 * k)); return Buffer.concat([Buffer.alloc(400, 0x11), w, Buffer.alloc(8960, 0xFF), Buffer.alloc(101, 0x22)]); })();
const el = {}, $ = id => el[id] ??= { style: {}, files: [] };
const sha256 = async b => crypto.createHash("sha256").update(new Uint8Array(b)).digest("hex");
const page = new Function("$", "sha256", "WAVEX", code + "; return { ETSI, unzipBin, etsiCrc, etsiParse, etsiTables, etsiPut, block: () => etsiBlock };")($, sha256, { b64: image.toString("base64") });
let fails = 0, n = 0; const check = (c, w) => { n++; if (!c) { fails++; console.log("FAIL " + w); } };
const throws = async f => { try { await f(); } catch (e) { return true; } return false; };
const ab = b => b.buffer.slice(b.byteOffset, b.byteOffset + b.length), same = (a, b) => Buffer.compare(Buffer.from(a), Buffer.from(b)) === 0;

function zip(files) {	// deflated, and stored for the last one
  const parts = [], dir = []; let at = 0;
  files.forEach(([name, data], i) => {
    const raw = Buffer.from(data), store = i === files.length - 1, body = store ? raw : zlib.deflateRawSync(raw), nm = Buffer.from(name);
    const h = Buffer.alloc(30); h.writeUInt32LE(0x04034b50, 0); h.writeUInt16LE(store ? 0 : 8, 8); h.writeUInt32LE(body.length, 18); h.writeUInt32LE(raw.length, 22); h.writeUInt16LE(nm.length, 26);
    const c = Buffer.alloc(46); c.writeUInt32LE(0x02014b50, 0); c.writeUInt16LE(store ? 0 : 8, 10); c.writeUInt32LE(body.length, 20); c.writeUInt32LE(raw.length, 24); c.writeUInt16LE(nm.length, 28); c.writeUInt32LE(at, 42);
    parts.push(h, nm, body); dir.push(c, nm); at += 30 + nm.length + body.length;
  });
  const d = Buffer.concat(dir), e = Buffer.alloc(22); e.writeUInt32LE(0x06054b50, 0); e.writeUInt16LE(files.length, 8); e.writeUInt16LE(files.length, 10); e.writeUInt32LE(d.length, 12); e.writeUInt32LE(at, 16);
  return ab(Buffer.concat([...parts, d, e]));
}
const nums = (count, k) => Array.from({ length: count }, (_, i) => ((i * k * 7919) % 65536) - 32768);
const table = (name, v) => `/* made up, 1, 2 */\nstatic Word16 ${name}[${v.length}] = {\n${v.join(", ")} };\n`;
const v = page.ETSI.tables.map((t, i) => nums(t[2], i + 1));
const clsp = table("dico1_clsp", v[0]) + table("dico2_clsp", v[1]) + table("dico3_clsp", v[2]), ener = table("t_qua_ener", v[3]);
const made = zip([["README.bin", "a firmware"], ["C-CODE/CLSP_334.TAB", clsp], ["C-CODE/ENER_QUA.TAB", ener]]);

const block = await page.etsiTables(made), dv = new DataView(block.buffer), flat = v.flat();
check(block.length === 8976 && dv.getUint32(0, true) === 0x54545443 && dv.getUint32(4, true) === 1 && dv.getUint32(8, true) === 8960, "the header");
check(dv.getUint32(12, true) === zlib.crc32(block.subarray(16)), "its CRC-32");
check(flat.length === 4480 && flat.every((x, i) => dv.getInt16(16 + 2 * i, true) === x), "every number, in order");
check(page.etsiParse("static Word16 t[4] = { 1, -2, /* 9, */ 3 * 2,\n 4 };", "t", 4).join() === "1,-2,6,4", "comments and products");
check(await throws(() => page.etsiParse("t[2] = { 1, x };", "t", 2)) && await throws(() => page.etsiParse("t[2] = { 1 };", "t", 2)) && await throws(() => page.etsiParse("t[1] = { 32768 };", "t", 1)), "wrong tables refused");
check(await throws(() => page.etsiTables(zip([["C-CODE/CLSP_334.TAB", clsp]]))) && await throws(() => page.etsiTables(ab(Buffer.from("not a zip")))), "an archive without them refused");
check(Buffer.from(await page.unzipBin(made)).toString() === "a firmware", "Baofeng's .bin still found in a zip");
const img = new Uint8Array(image), out = page.etsiPut(img, block);
check(same(out, Buffer.concat([image.subarray(0, 400), block, image.subarray(9376)])) && same(img, image), "put in their place, in a copy");
check(same(page.etsiPut(out, block), out), "an image that has them already");
const twice = Buffer.concat([image, Buffer.alloc(3), image]), half = image.subarray(0, 9000), other = Buffer.from(image); other[500] = 0;
for (const [b, w] of [[twice, "two places"], [half, "half a place"], [other, "a place in use"], [Buffer.alloc(20000), "no place"]]) check(await throws(() => page.etsiPut(new Uint8Array(b), block)), w + " refused");

const pick = async f => { $("etsi").files = f ? [{ arrayBuffer: async () => f }] : []; await $("etsi").onchange(); return $("stEtsi").textContent; };
check(/isn't the file/.test(await pick(made)) && !page.block(), "an unknown archive is not used");
page.ETSI.known.push(await sha256(made));
check(/will have sound/.test(await pick(made)) && same(page.block(), block), "a known one is");
check(/without sound/.test(await pick(null)) && !page.block(), "and no longer once it is taken away");

if (process.argv.length > 4) {
  const [z, i, want] = process.argv.slice(2, 5).map(f => fs.readFileSync(f));
  check(/will have sound/.test(await pick(ab(z))) && same(page.etsiPut(new Uint8Array(i), page.block()), want), "ETSI's archive: the same image as tools/tetra_tables.py");
}
console.log(`tetra_web: ${n} checks, ${fails} failed`); process.exit(fails ? 1 : 0);
