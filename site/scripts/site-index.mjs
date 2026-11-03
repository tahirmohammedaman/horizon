// After the build: a list of every page and evidence file on the site, with
// its title, for the 404 page to guess which entry a broken address meant.
// Written to dist/site-index.json; the 404 page fetches it only when shown.
import { readFileSync, readdirSync, statSync, writeFileSync } from "node:fs";
import path from "node:path";

const DIST = path.resolve("dist");
const SKIP = /^\/(?:_astro|figures|media)\/|^\/(?:404\.html|site-index\.json|favicon\.svg|_headers)$/;
const out = [];
(function walk(dir) {
  for (const name of readdirSync(dir).sort()) {
    const p = path.join(dir, name);
    if (statSync(p).isDirectory()) { walk(p); continue; }
    let url = "/" + path.relative(DIST, p).split(path.sep).join("/");
    if (SKIP.test(url)) continue;
    let title = path.posix.basename(url);
    if (url.endsWith(".html")) {
      const m = /<title>([^<]*)<\/title>/.exec(readFileSync(p, "utf8"));
      if (m) title = m[1].replace(/ · Horizon$/, "").replace(/&amp;/g, "&").replace(/&#39;/g, "'").replace(/&quot;/g, '"');
      if (url.endsWith("/index.html")) url = url.slice(0, -"index.html".length);
    }
    out.push([url, title]);
  }
})(DIST);
writeFileSync(path.join(DIST, "site-index.json"), JSON.stringify(out));
console.log(`site index: ${out.length} entries, ${(JSON.stringify(out).length / 1024).toFixed(1)} KB`);
