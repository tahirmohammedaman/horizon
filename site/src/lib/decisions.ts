// The published decisions: docs/showcase/decisions.md, grouped by theme
// under "## " headings, one entry per "### Dnn".

import { read, slugify } from "./repo";
import { curl } from "./markdown";

export interface Decision {
  n: number;
  title: string;
  /** The theme it is filed under. */
  theme: string;
  /** The entry's markdown, without its heading. */
  body: string;
}

export interface Theme {
  title: string;
  id: string;
  /** The theme's one-paragraph introduction, markdown. */
  intro: string;
  decisions: Decision[];
}

let cache: Theme[] | null = null;

export function themes(): Theme[] {
  if (!cache) {
    const text = read("docs/showcase/decisions.md");
    cache = [];
    let theme: Theme | null = null;
    for (const part of text.split(/^(?=##+ )/m)) {
      const head = /^(##+) (.*)$/m.exec(part);
      if (!head) continue;
      const body = part.slice(part.indexOf("\n") + 1).replace(/\n---\s*$/, "").trim();
      if (head[1] === "##") {
        theme = { title: curl(head[2].trim()), id: slugify(head[2].trim()), intro: body, decisions: [] };
        cache.push(theme);
        continue;
      }
      const m = /^D(\d+) — (.*)$/.exec(head[2]);
      if (head[1] !== "###" || !m) continue;
      if (!theme) throw new Error(`decisions.md: D${m[1]} is not under a "## " theme`);
      theme.decisions.push({ n: +m[1], title: curl(m[2].trim()), theme: theme.title, body });
    }
  }
  return cache;
}

export const decisions = (): Decision[] => themes().flatMap((t) => t.decisions);

export const decisionsIntro = () => read("docs/showcase/decisions.md").split(/^(?:---\s*\n+)?## /m)[0].replace(/^# .*\n/, "").trim();

export function publishedDecisions(): Set<number> {
  return new Set(decisions().map((d) => d.n));
}
