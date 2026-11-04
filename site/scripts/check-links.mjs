// After the build: every link and asset on every page must resolve inside
// dist/, every #fragment on a site page must exist there, and no page may
// leak a local path (D53). Any failure fails the build.
import { existsSync, readFileSync, readdirSync, statSync } from "node:fs";
import path from "node:path";

import { LEAKS } from "../src/lib/repo.ts";

const DIST = path.resolve("dist");
const pages = [];
const textFiles = [];
(function walk(dir) {
  for (const name of readdirSync(dir)) {
    const p = path.join(dir, name);
    if (statSync(p).isDirectory()) walk(p);
    else {
      if (p.endsWith(".html")) pages.push(p);
      if (/\.(html|log|sh|py|txt|csv|json|ps1|patch|h|tsv|css|js)$/.test(p)) textFiles.push(p);
    }
  }
})(DIST);

const idsCache = new Map();
function ids(file) {
  if (!idsCache.has(file)) {
    const html = readFileSync(file, "utf8");
    idsCache.set(file, new Set([...html.matchAll(/\sid="([^"]+)"/g)].map((m) => m[1])));
  }
  return idsCache.get(file);
}

function target(urlPath) {
  const p = path.join(DIST, decodeURIComponent(urlPath));
  if (urlPath.endsWith("/")) return existsSync(path.join(p, "index.html")) ? path.join(p, "index.html") : null;
  if (existsSync(p) && statSync(p).isFile()) return p;
  if (existsSync(path.join(p, "index.html"))) return path.join(p, "index.html");
  return null;
}

const broken = [];
let checked = 0;
for (const page of pages) {
  const html = readFileSync(page, "utf8");
  const from = "/" + path.relative(DIST, page).split(path.sep).join("/");
  // data-poster(-small): a clip's stills, set as its poster on approach.
  for (const m of html.matchAll(/\s(?:href|src|poster|data-poster|data-poster-small)="([^"]*)"/g)) {
    const url = m[1].replace(/&amp;/g, "&");
    if (/^(https?:|mailto:|data:)/.test(url)) continue;
    checked++;
    let [p, frag] = url.split("#");
    if (p === "") p = from; // same-page fragment
    if (!p.startsWith("/")) p = path.posix.join(path.posix.dirname(from), p);
    p = p.split("?")[0];
    const file = target(p);
    if (!file) { broken.push(`${from}: ${url} (no such page or file)`); continue; }
    // Fragments are checked on every built page (index.html: chapters, the
    // rendered record, studies, source); the replay pages are single .html
    // files that resolve #game-N in script, so they are left to it.
    if (frag && file.endsWith("index.html")) {
      if (!ids(file).has(decodeURIComponent(frag))) broken.push(`${from}: ${url} (no #${frag} there)`);
    }
  }
}

const leaks = textFiles.filter((f) => LEAKS.test(readFileSync(f, "utf8"))).map((f) => path.relative(DIST, f));

console.log(`links: ${checked} checked on ${pages.length} pages; ${broken.length} broken; ${leaks.length} files with a local path`);
for (const b of broken.slice(0, 80)) console.log("  broken " + b);
if (broken.length > 80) console.log(`  ... and ${broken.length - 80} more`);
for (const l of leaks) console.log("  leak " + l);
process.exit(broken.length || leaks.length ? 1 : 0);
