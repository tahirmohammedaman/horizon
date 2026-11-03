// The published decisions: docs/showcase/decisions.md, one entry per "### Dnn".

import { read } from "./repo";

export interface Decision {
  n: number;
  title: string;
  /** The entry's markdown, without its heading. */
  body: string;
}

let cache: Decision[] | null = null;

export function decisions(): Decision[] {
  if (!cache) {
    const text = read("docs/showcase/decisions.md");
    cache = text
      .split(/^(?=### D\d+ )/m)
      .filter((part) => part.startsWith("### D"))
      .map((part) => {
        const [head, ...rest] = part.split("\n");
        const m = /^### D(\d+) — (.*)$/.exec(head);
        if (!m) throw new Error(`decisions.md: bad heading ${head}`);
        return { n: +m[1], title: m[2].trim(), body: rest.join("\n").trim() };
      });
  }
  return cache;
}

export const decisionsIntro = () => read("docs/showcase/decisions.md").split(/^### D/m)[0].replace(/^# .*\n/, "").trim();

export function publishedDecisions(): Set<number> {
  return new Set(decisions().map((d) => d.n));
}
