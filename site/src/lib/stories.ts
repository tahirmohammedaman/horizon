// The story bank: docs/showcase/stories.md, split at each "### " into one
// story with its three layers (D46). A chapter places a story by its slug,
// so a story is fixed once in stories.md and every page follows.

import { read, slugify } from "./repo";
import { curl, render } from "./markdown";

export interface Story {
  slug: string;
  title: string;
  /** The "## " section of stories.md it sits under. */
  section: string;
  hook: string;
  hood: string;
  evidence: string;
  /** Anything after the three layers (a table, a note), rendered as is. */
  more: string;
}

const FROM = "docs/showcase/stories.md";

function layer(body: string, name: string, next: string[]): string {
  const start = body.indexOf(`**${name}.**`);
  if (start < 0) return "";
  let end = body.length;
  for (const other of next) {
    const at = body.indexOf(`**${other}.**`, start + 1);
    if (at >= 0 && at < end) end = at;
  }
  return body.slice(start + name.length + 5, end).trim();
}

let cache: Story[] | null = null;

export function stories(): Story[] {
  if (cache) return cache;
  const text = read(FROM);
  const out: Story[] = [];
  let section = "";
  for (const part of text.split(/^(?=##+ )/m)) {
    const head = /^(##+) (.*)$/m.exec(part);
    if (!head) continue;
    if (head[1] === "##") {
      section = head[2].trim();
      continue;
    }
    if (head[1] !== "###") continue;
    const title = head[2].trim();
    const body = part.slice(part.indexOf("\n") + 1).replace(/\n---\s*$/, "").trim();
    const names = ["The hook", "Under the hood", "Evidence"];
    const hook = layer(body, "The hook", names);
    const hood = layer(body, "Under the hood", names);
    const evidence = layer(body, "Evidence", names);
    if (!hook || !evidence) throw new Error(`stories.md: "${title}" lacks a hook or evidence`);
    out.push({
      slug: slugify(title),
      title: curl(title),
      section,
      hook: render(hook, { from: FROM }),
      hood: render(hood, { from: FROM }),
      evidence: render(evidence, { from: FROM }),
      more: "",
    });
  }
  const seen = new Set<string>();
  for (const s of out) {
    if (seen.has(s.slug)) throw new Error(`stories.md: two stories share the slug ${s.slug}`);
    seen.add(s.slug);
  }
  cache = out;
  return out;
}

export function story(slug: string): Story {
  const s = stories().find((x) => x.slug === slug);
  if (!s) throw new Error(`no story "${slug}" in stories.md (known: ${stories().map((x) => x.slug).join(", ")})`);
  return s;
}
