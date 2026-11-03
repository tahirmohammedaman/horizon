// After the build: every character a page shows must be in one of the three
// subset fonts (src/fonts/coverage.json, written by scripts/subset-fonts.py)
// or on its short list of symbols the system font draws. A character in none
// of them would quietly fall back to Georgia or Arial in the middle of a
// line. Any miss fails the build and names the character and a page.
import { readFileSync, readdirSync, statSync } from "node:fs";
import path from "node:path";

const DIST = path.resolve("dist");
const cov = JSON.parse(readFileSync("src/fonts/coverage.json", "utf8"));
const known = new Set(Object.values(cov).flat());

const files = [];
(function walk(dir) {
  for (const name of readdirSync(dir)) {
    const p = path.join(dir, name);
    if (statSync(p).isDirectory()) walk(p);
    else if (p.endsWith(".html") || (p.endsWith(".json") && p.includes(`${path.sep}figures${path.sep}`))) files.push(p);
  }
})(DIST);

const entity = (s) =>
  s.replace(/&#x([0-9a-f]+);/gi, (_, h) => String.fromCodePoint(parseInt(h, 16)))
    .replace(/&#(\d+);/g, (_, d) => String.fromCodePoint(+d))
    .replace(/&nbsp;/g, " ").replace(/&[a-z]+;/gi, " ");

const missing = new Map();
let checked = 0;
for (const f of files) {
  let text = readFileSync(f, "utf8");
  if (f.endsWith(".html")) {
    // Pages with their own styling (the standalone replay viewer) don't set
    // in these fonts.
    if (!text.includes("/_astro/")) continue;
    const shown = [...text.matchAll(/\sdata-l="([^"]*)"/g)].map((m) => m[1]).join(" ");
    text = text.replace(/<(script|style)\b[\s\S]*?<\/\1>/gi, " ").replace(/<!--[\s\S]*?-->/g, " ").replace(/<[^>]*>/g, " ") + " " + shown;
    text = entity(text);
  } else {
    text = JSON.stringify(JSON.parse(text), (k, v) => v).replace(/\\u([0-9a-f]{4})/gi, (_, h) => String.fromCharCode(parseInt(h, 16)));
  }
  checked++;
  for (const ch of new Set(text)) {
    const cp = ch.codePointAt(0);
    if (cp < 0x20 || known.has(cp)) continue;
    if (!missing.has(ch)) missing.set(ch, path.relative(DIST, f));
  }
}

if (missing.size) {
  console.error(`check-glyphs: ${missing.size} character(s) in no font:`);
  for (const [ch, where] of missing) console.error(`  ${ch} U+${ch.codePointAt(0).toString(16).toUpperCase().padStart(4, "0")}  first on ${where}`);
  console.error("Add them to EXTRAS (or SYSTEM) in scripts/subset-fonts.py and run it.");
  process.exit(1);
}
console.log(`check-glyphs: ${checked} files, every character in a font`);
