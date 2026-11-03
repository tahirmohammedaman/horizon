// The evidence pages: the results record rendered, and every cited source
// file as a read-only page (D53).

import { existsSync, readdirSync, readFileSync, statSync } from "node:fs";
import path from "node:path";

import { commit, read, redact, repoPath, slugify, trackedFiles } from "./repo";
import { highlight, languageOf, render, sourcesCited } from "./markdown";
import { stories } from "./stories";
import { gameSections } from "./games";
import { clips } from "./clips";
import { decisions, decisionsIntro } from "./decisions";

/** Tracked markdown under docs/results/, README excluded (it is /evidence/). */
export function resultsPages(): string[] {
  return [...trackedFiles()]
    .filter((f) => f.startsWith("docs/results/") && f.endsWith(".md") && f !== "docs/results/README.md")
    .sort();
}

/** Every tracked file under docs/results/ that is served as a file. */
export function resultsFiles(): string[] {
  return [...trackedFiles()].filter((f) => f.startsWith("docs/results/") && !f.endsWith(".md") && !f.endsWith(".pyc")).sort();
}

export function renderResult(rel: string): string {
  return render(read(rel), { from: rel });
}

export function renderDecision(body: string): string {
  return render(body, { from: "docs/showcase/decisions.md" });
}

let collected = false;

/** Renders everything once, so every source file any page cites is known
 *  before the /source/ pages are listed. */
export function citedSources(): string[] {
  if (!collected) {
    stories();
    gameSections();
    clips();
    render(decisionsIntro(), { from: "docs/showcase/decisions.md" });
    for (const d of decisions()) renderDecision(d.body);
    render(read("docs/results/README.md"), { from: "docs/results/README.md" });
    for (const rel of resultsPages()) renderResult(rel);
    render(read("docs/showcase/README.md"), { from: "docs/showcase/README.md" });
    render(read("docs/showcase/recordings.md"), { from: "docs/showcase/recordings.md" });
    // Chapters cite code in their own prose too.
    const dir = path.resolve("src", "chapters");
    for (const f of readdirSync(dir)) {
      if (f.endsWith(".mdx")) render(readFileSync(path.join(dir, f), "utf8").replace(/^---[\s\S]*?---/, ""), { from: "site/src/chapters/x.mdx" });
    }
    collected = true;
  }
  return [...sourcesCited].sort();
}

// ---- who cites what --------------------------------------------------------

export type CiteKind = "chapter" | "story" | "game" | "clip" | "row" | "study" | "record" | "decision";

/** A place on the site that links to a piece of evidence. */
export interface Cite {
  kind: CiteKind;
  label: string;
  href: string;
}

const KIND_ORDER: CiteKind[] = ["chapter", "story", "game", "clip", "row", "study", "record", "decision"];

/** Short name of a results page: its title without "Study: " and the
 *  parenthesised phase. */
export function resultTitle(rel: string): string {
  const h1 = /^# (.*)$/m.exec(read(rel))?.[1] ?? rel;
  return h1.replace(/^Study:\s*/, "").replace(/\s*\((?:G\d+|M\d+)[^)]*\)/g, "").replace(/^(?!gen\d)./, (c) => c.toUpperCase());
}

/** The same, cut at its dash: "NNUE groundwork", for lists of citations. */
export function resultShort(rel: string): string {
  return resultTitle(rel).split(/ — |: /)[0];
}

let citeCache: Map<string, Cite[]> | null = null;

/** Every link on the site's record-reading pages, indexed by target: the
 *  path without its fragment, and for /decisions/ and /source/ also with
 *  it. So a raw log knows which ledger rows, stories and studies cite it. */
export function citations(): Map<string, Cite[]> {
  if (citeCache) return citeCache;
  const map = new Map<string, Cite[]>();
  const add = (html: string, cite: Cite) => {
    const seen = new Set<string>();
    for (const m of html.matchAll(/\shref="([^"]+)"/g)) {
      const href = m[1].replace(/&amp;/g, "&");
      if (!href.startsWith("/")) continue;
      const keys = [href.split("#")[0]];
      if (href.includes("#") && /^\/(decisions|evidence\/results\/ledger|source)\//.test(href)) keys.push(href);
      for (const key of keys) {
        if (seen.has(key) || key === cite.href.split("#")[0]) continue;
        seen.add(key);
        const list = map.get(key) ?? [];
        if (!list.some((c) => c.href === cite.href)) list.push(cite);
        map.set(key, list);
      }
    }
  };
  // The ledger, row by row; what isn't in a row is "the ledger".
  const ledger = renderResult("docs/results/ledger.md");
  const rest = ledger.replace(/<tr id="row-(\d+)">([\s\S]*?)<\/tr>/g, (_all, n: string, row: string) => {
    add(row, { kind: "row", label: `Row ${n}`, href: `/evidence/results/ledger/#row-${n}` });
    return "";
  });
  add(rest, { kind: "record", label: "Ledger", href: "/evidence/results/ledger/" });
  for (const rel of resultsPages()) {
    if (rel === "docs/results/ledger.md") continue;
    const study = rel.startsWith("docs/results/studies/");
    add(renderResult(rel), { kind: study ? "study" : "record", label: study ? `${resultShort(rel)} (study)` : resultShort(rel), href: `/evidence/results/${rel.slice(13, -3)}/` });
  }
  for (const s of stories()) add(s.hook + s.hood + s.evidence + s.more, { kind: "story", label: s.title, href: `/stories/#${s.slug}` });
  for (const g of gameSections().flatMap((sec) => sec.games)) add(g.body, { kind: "game", label: g.title, href: `/games/#${g.slug}` });
  for (const c of clips()) add(c.what, { kind: "clip", label: c.name, href: `/clips/#clip-${c.name}` });
  for (const d of decisions()) add(renderDecision(d.body), { kind: "decision", label: `D${d.n}`, href: `/decisions/#d${d.n}` });
  const dir = path.resolve("src", "chapters");
  for (const f of readdirSync(dir).filter((f) => f.endsWith(".mdx")).sort()) {
    const text = readFileSync(path.join(dir, f), "utf8");
    const n = +(/^n:\s*(\d+)/m.exec(text)?.[1] ?? 0);
    const slug = /^slug:\s*"?([\w-]+)"?/m.exec(text)?.[1] ?? f.replace(/\.mdx$/, "");
    add(render(text.replace(/^---[\s\S]*?---/, ""), { from: "site/src/chapters/x.mdx" }), { kind: "chapter", label: `Chapter ${n}`, href: `/chapters/${slug}/` });
  }
  for (const list of map.values()) {
    list.sort((a, b) => KIND_ORDER.indexOf(a.kind) - KIND_ORDER.indexOf(b.kind) || a.href.localeCompare(b.href, "en", { numeric: true }));
  }
  citeCache = map;
  return map;
}

export const citesOf = (href: string): Cite[] => citations().get(href) ?? [];

// ---- the evidence index ----------------------------------------------------

/** The record's own descriptions of its files: the table in its README. */
export function readmeDescriptions(): Map<string, string> {
  const out = new Map<string, string>();
  for (const line of read("docs/results/README.md").split("\n")) {
    const m = /^\| \[`([^`]+)`\]\([^)]*\) \| (.*) \|$/.exec(line);
    if (m) out.set(`docs/results/${m[1]}`, m[2]);
  }
  return out;
}

/** The studies, in the order the work happened. */
export const STUDY_ORDER = [
  "m5-search-ablation", "m7-classic-eval", "m9-tuning", "nnue-groundwork", "gen0",
  "gen1-datagen-games", "gen1", "gen2", "rating-anchor", "comparison", "road-not-taken",
  "bugs-found-by-playing",
];

export function studies(): string[] {
  const all = resultsPages().filter((r) => r.startsWith("docs/results/studies/"));
  const at = (r: string) => {
    const i = STUDY_ORDER.indexOf(r.slice(21, -3));
    return i < 0 ? STUDY_ORDER.length : i;
  };
  return all.sort((a, b) => at(a) - at(b) || a.localeCompare(b));
}

/** The phases the raw files belong to, by file-name prefix, with what each
 *  phase did (PROGRESS's phase titles, for an outside reader). */
export const PHASES: [RegExp, string, string][] = [
  [/^g4-/, "G4", "Training throughput; gen0 launched"],
  [/^g5-/, "G5", "gen0 exported, parity checked"],
  [/^g6-/, "G6", "HorizonNN plays"],
  [/^g7-/, "G7", "A probe for self-play data"],
  [/^g8-/, "G8", "Self-play data generation"],
  [/^g9-/, "G9", "gen1's data generation launched"],
  [/^g10-/, "G10", "gen1's data; gen1 training"],
  [/^g11-/, "G11", "gen1's gate"],
  [/^g12-/, "G12", "gen2's data; gen2 training"],
  [/^g13-/, "G13", "gen2's gate and the rating anchor"],
  [/^g14-/, "G14", "Classic vs NN, three ways"],
  [/^g15-/, "G15", "Planning the site; perft"],
  [/^g16-/, "G16", "The road not taken"],
  [/^g16b-/, "G16b", "The mate-stop fix"],
  [/^site-/, "Site", "The site redesign"],
];
const EARLY = "M5–M10";
const EARLY_TITLE = "On the first machine";

export interface EvidenceFile {
  rel: string;
  name: string;
  href: string;
  kind: string;
  bytes: number;
  cites: Cite[];
}

export interface PhaseGroup {
  id: string;
  phase: string;
  title: string;
  files: EvidenceFile[];
  bytes: number;
}

function kindOf(name: string): string {
  if (name.endsWith(".jsonl.gz")) return "games";
  if (name.endsWith(".md")) return "page";
  const ext = name.slice(name.lastIndexOf(".") + 1).toLowerCase();
  return ({ log: "log", txt: "text", sh: "script", py: "script", ps1: "script", patch: "patch", h: "code", html: "replay", json: "data", csv: "data", tsv: "data", gz: "data" } as Record<string, string>)[ext] ?? ext;
}

export function fileHref(rel: string): string {
  const rest = rel.slice("docs/results/".length);
  return rest.endsWith(".md") ? `/evidence/results/${rest.slice(0, -3)}/` : `/evidence/results/${rest}`;
}

function sizeOf(rel: string): number {
  if (rel.endsWith(".md")) return statSync(repoPath(rel)).size;
  const copied = path.resolve("public", "evidence", "results", rel.slice("docs/results/".length));
  return existsSync(copied) ? statSync(copied).size : statSync(repoPath(rel)).size;
}

/** The raw files (and the rendered raw pages), grouped by the phase that
 *  made them, oldest first; then the replay pages beside the studies. */
export function rawGroups(): PhaseGroup[] {
  const raw = [...resultsFiles(), ...resultsPages()].filter((f) => f.startsWith("docs/results/raw/")).sort((a, b) => a.localeCompare(b, "en", { numeric: true }));
  const groups = new Map<string, PhaseGroup>();
  const group = (phase: string, title: string) => {
    if (!groups.has(phase)) groups.set(phase, { id: `files-${slugify(phase)}`, phase, title, files: [], bytes: 0 });
    return groups.get(phase)!;
  };
  group(EARLY, EARLY_TITLE);
  for (const p of PHASES) group(p[1], p[2]);
  const entry = (rel: string): EvidenceFile => {
    const href = fileHref(rel);
    return { rel, name: rel.slice(rel.lastIndexOf("/") + 1), href, kind: kindOf(rel), bytes: sizeOf(rel), cites: citesOf(href) };
  };
  for (const rel of raw) {
    const name = rel.slice("docs/results/raw/".length);
    const hit = PHASES.find(([re]) => re.test(name));
    const g = hit ? group(hit[1], hit[2]) : group(EARLY, EARLY_TITLE);
    g.files.push(entry(rel));
  }
  const replays = group("Replays", "Replay pages beside the studies");
  for (const rel of resultsFiles().filter((f) => f.startsWith("docs/results/studies/"))) replays.files.push(entry(rel));
  for (const g of groups.values()) g.bytes = g.files.reduce((s, f) => s + f.bytes, 0);
  return [...groups.values()].filter((g) => g.files.length > 0);
}

export function formatBytes(n: number): string {
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${(n / 1024).toFixed(n < 10 * 1024 ? 1 : 0)} KB`;
  return `${(n / 1024 / 1024).toFixed(1)} MB`;
}

export function sourcePage(rel: string): { html: string; lines: number; commit: string } {
  const text = redact(read(rel));
  let n = 0;
  const html = highlight(text.replace(/\n$/, ""), languageOf(rel)).replace(/<span class="line">/g, () => `<span class="line" id="L${++n}">`);
  return { html, lines: n, commit: commit() };
}
