// The PC page's canned APRS message code (tools/flasher-template.html) on node: a sector for canned_host and canned_test.sh.
// node tests/canned_web.mjs out.bin
import fs from "fs";
const html = fs.readFileSync(new URL("../tools/flasher-template.html", import.meta.url), "utf8");
const a = html.indexOf("const CN_MAX = "), b = html.indexOf("function cnRow");
if (a < 0 || b < 0) throw new Error("the canned message code is not in the page");
const { CN_OWN, cnEncode, cnDecode, cnClean } = new Function(html.slice(a, b) + "; return { CN_OWN, cnEncode, cnDecode, cnClean };")();
let fails = 0, n = 0; const check = (c, w) => { n++; if (!c) { fails++; console.log("FAIL " + w); } };
const refused = (l, re) => { try { cnClean(l); return false; } catch (e) { return re.test(e.message); } };
const list = [{ to: "email-2", text: "me@example.com On the summit" }, { to: " ", text: " 73, thanks  " }, { to: "WXYZAB-15", text: "x".repeat(67) }];
const sec = cnEncode(list), back = cnDecode(sec);
check(sec.length === 4096 && back.length === 3, "three in, three out, one sector");
check(back[0].to === "EMAIL-2" && back[0].text === list[0].text, "the recipient in capitals, the text as typed");
check(back[1].to === "" && back[1].text === " 73, thanks  ", "no recipient; the spaces around the text kept");
check(back[2].to === "WXYZAB-15" && back[2].text.length === 67, "the longest ones");
check(cnClean([{ text: "It\u2019s \u201Cok\u201D \u2013 Jos\u00e9" }])[0].text === "It's \"ok\" - Jose", "typed quotes, dashes and accents made plain");
check(refused([{ text: "a{b" }], /message 1.*\{/) && refused([{ text: "ok" }, { text: "hi \u{1F600}" }], /message 2/), "what APRS can't carry is refused, by its number");
check(refused([{ text: "x".repeat(68) }], /68/) && refused([{ text: "  " }], /empty/), "too long, or empty: refused");
check(["TOOLONGCALL", "A-16", "A B", "-3", "A-"].every(to => refused([{ to, text: "x" }], /isn't a callsign/)), "a bad recipient is refused");
check(cnClean([{ to: "ANSRVR", text: "x" }, { to: "OTA", text: "x" }]).length === 2, "services are fine");
check(refused(Array(21).fill({ text: "x" }), /20/) && cnClean(Array(20).fill({ text: "x" })).length === 20, "20 at most");
check(cnDecode(new Uint8Array(4096).fill(0xFF)).length === 0 && cnDecode(cnEncode([])).length === 0, "an erased sector or an empty list: none of yours");
const own = fs.readFileSync(new URL("../src/canned.c", import.meta.url), "utf8").match(/own\[\] = \{([^}]*)\}/)[1];
check(JSON.stringify(JSON.parse("[" + own + "]")) === JSON.stringify(CN_OWN), "the page's copy of WaveX's own is the radio's");
fs.writeFileSync(process.argv[2] || "/tmp/canned_web.bin", sec);
console.log(`canned_web: ${n} checks, ${fails} failed`); process.exit(fails ? 1 : 0);
