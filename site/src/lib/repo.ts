// Where things are, and what the site may show of them.
//
// The site reads the repo at build time (one source of truth: stories.md,
// games.md, recordings.md, docs/results/). Two rules apply to everything it
// copies or renders: only tracked files are published, and local paths are
// redacted in the copy, never in the originals (D53).

import { execFileSync } from "node:child_process";
import { existsSync, readFileSync } from "node:fs";
import path from "node:path";

/** The repo root (the site is built from `site/`). */
export const REPO = path.resolve(process.cwd(), "..");

export const repoPath = (rel: string) => path.join(REPO, ...rel.split("/"));

export function read(rel: string): string {
  return readFileSync(repoPath(rel), "utf8");
}

let tracked: Set<string> | null = null;

/** Files git tracks, as repo-relative paths with forward slashes. */
export function trackedFiles(): Set<string> {
  if (!tracked) {
    const out = execFileSync("git", ["ls-files", "-z"], { cwd: REPO, encoding: "utf8", maxBuffer: 1 << 26 });
    tracked = new Set(out.split("\0").filter(Boolean));
  }
  return tracked;
}

export const isTracked = (rel: string) => trackedFiles().has(rel) && existsSync(repoPath(rel));

let head: string | null = null;

/** The commit the site was built from, short. */
export function commit(): string {
  if (!head) head = execFileSync("git", ["rev-parse", "--short", "HEAD"], { cwd: REPO, encoding: "utf8" }).trim();
  return head;
}

// Longest first: a repo path is rewritten before the home folder under it.
const REDACTIONS: [RegExp, string][] = [
  // Either slash: Windows paths in the record are written with backslashes.
  [/(?:\/mnt\/c|[Cc]:)[\\/]+Users[\\/]+tahir[\\/]+projects[\\/]+horizon/g, "<repo>"],
  [/\/var\/home\/cyberhelmet\/projects\/horizon/g, "<repo>"],
  [/(?:\/mnt\/c|[Cc]:)[\\/]+Users[\\/]+tahir/g, "<home>"],
  [/\/(?:var\/)?home\/cyberhelmet/g, "<home>"],
  [/cyberhelmet/g, "<user>"],
  [/tahirmohammedaman@gmail\.com/g, "<email>"],
];

/** Local paths, the WSL user name and the email, rewritten for publishing. */
export function redact(text: string): string {
  for (const [re, to] of REDACTIONS) text = text.replace(re, to);
  return text;
}

/** For the final check on dist/ (G22 runs it before uploading). */
export const LEAKS = /(?:\/mnt\/c|[Cc]:)[\\/]+Users[\\/]+tahir|cyberhelmet|tahirmohammedaman@/;

export function slugify(title: string): string {
  return title
    .toLowerCase()
    .normalize("NFKD")
    .replace(/[̀-ͯ]/g, "")
    .replace(/[`*_"“”‘’'!?.,:;()]/g, "")
    .replace(/[^a-z0-9]+/g, "-")
    .replace(/^-+|-+$/g, "");
}
