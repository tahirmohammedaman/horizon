// The evidence pages: the results record rendered, and every cited source
// file as a read-only page (D53).

import { readdirSync, readFileSync } from "node:fs";
import path from "node:path";

import { commit, read, redact, trackedFiles } from "./repo";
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

export function sourcePage(rel: string): { html: string; lines: number; commit: string } {
  const text = redact(read(rel));
  let n = 0;
  const html = highlight(text.replace(/\n$/, ""), languageOf(rel)).replace(/<span class="line">/g, () => `<span class="line" id="L${++n}">`);
  return { html, lines: n, commit: commit() };
}
