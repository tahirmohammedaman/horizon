// Copies the evidence into public/ before every build (D53): the results
// record, the clips' sources and the replay page. Only tracked files, and
// local paths redacted in the copy (never in the originals). Markdown under
// docs/results/ is not copied: the site renders it as pages instead.
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";

import { REPO, redact, repoPath, trackedFiles } from "../src/lib/repo.ts";

const PUBLIC = path.resolve("public");
const TEXT = new Set([".log", ".sh", ".py", ".txt", ".csv", ".json", ".ps1", ".patch", ".h", ".html", ".tsv", ".md"]);
const SKIP = new Set([".pyc"]);

function copy(rel, to) {
  const ext = path.extname(rel).toLowerCase();
  if (SKIP.has(ext)) return 0;
  mkdirSync(path.dirname(to), { recursive: true });
  if (TEXT.has(ext)) writeFileSync(to, redact(readFileSync(repoPath(rel), "utf8")));
  else copyFileSync(repoPath(rel), to);
  return 1;
}

for (const dir of ["evidence", "replays"]) rmSync(path.join(PUBLIC, dir), { recursive: true, force: true });

let n = 0;
for (const rel of trackedFiles()) {
  if (rel.startsWith("docs/results/") && !rel.endsWith(".md")) {
    n += copy(rel, path.join(PUBLIC, "evidence", "results", rel.slice("docs/results/".length)));
  } else if (rel.startsWith("docs/showcase/recordings/")) {
    n += copy(rel, path.join(PUBLIC, "evidence", "showcase", "recordings", path.basename(rel)));
  } else if (rel.startsWith("docs/showcase/replays/")) {
    n += copy(rel, path.join(PUBLIC, "replays", path.basename(rel)));
  }
}

// Cloudflare Pages serves by extension; logs and scripts should read as text
// in the browser, not download.
const headers = [".log", ".sh", ".py", ".txt", ".csv", ".ps1", ".patch", ".h", ".tsv"]
  .map((ext) => `/evidence/*${ext}\n  Content-Type: text/plain; charset=utf-8\n`)
  .join("");
writeFileSync(path.join(PUBLIC, "_headers"), headers);

console.log(`evidence: ${n} files copied from ${path.basename(REPO)} (redacted where text)`);
