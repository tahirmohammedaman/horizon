// What a chapter holds, in reading order, read from its MDX source: the
// sections, the stories, the figures (charts, games, clips, positions) and,
// for each glossary term, the place a reader first meets it. The chapter
// page (lib/chapter.ts) and the components that mark terms (the prose
// paragraphs, stories and games) all ask this one module, so they agree.

import { readFileSync, readdirSync } from "node:fs";
import path from "node:path";

/** The repo root (the site is built from `site/`). */
const REPO = path.resolve(process.cwd(), "..");
const read = (rel) => readFileSync(path.join(REPO, ...rel.split("/")), "utf8");
export const CHAPTER_DIR = path.join(REPO, "site", "src", "chapters");

/** As repo.ts's slugify: the slug a heading gets. */
export function slugify(title) {
  return title
    .toLowerCase()
    .normalize("NFKD")
    .replace(/[̀-ͯ]/g, "")
    .replace(/[`*_"“”‘’'!?.,:;()]/g, "")
    .replace(/[^a-z0-9]+/g, "-")
    .replace(/^-+|-+$/g, "");
}

// ---- the glossary --------------------------------------------------------

let glossaryCache = null;

/** docs/showcase/glossary.md: one entry per "### ", with its match pattern. */
export function glossary() {
  if (glossaryCache) return glossaryCache;
  const out = [];
  for (const part of read("docs/showcase/glossary.md").split(/^### /m).slice(1)) {
    const term = part.slice(0, part.indexOf("\n")).trim();
    const m = /<!-- match: (.*?) -->/.exec(part);
    if (!m) throw new Error(`glossary.md: "${term}" has no match line`);
    const def = part.slice(m.index + m[0].length).replace(/\s+/g, " ").trim();
    out.push({ id: slugify(term), term, pattern: m[1], def });
  }
  glossaryCache = out;
  return out;
}

export const termRegex = (t) => new RegExp(t.pattern);

/** The text a reader sees in a piece of markdown, without link targets,
 *  inline code or link text (terms are never marked inside a link). */
export function plain(markdown) {
  return markdown
    .replace(/`[^`]*`/g, " ")
    .replace(/\[([^\]]*)\]\([^)]*\)/g, " ")
    .replace(/<[^>]+>/g, " ")
    .replace(/[*_]/g, "");
}

// ---- stories and games, as the reader meets them -------------------------

let hooks = null;

/** Each story's hook (the layer for everyone), by slug. */
function storyHooks() {
  if (hooks) return hooks;
  hooks = new Map();
  for (const part of read("docs/showcase/stories.md").split(/^### /m).slice(1)) {
    const title = part.slice(0, part.indexOf("\n")).trim();
    const start = part.indexOf("**The hook.**");
    if (start < 0) continue;
    const ends = ["**Under the hood.**", "**Evidence.**"].map((x) => part.indexOf(x, start)).filter((x) => x > 0);
    hooks.set(slugify(title), part.slice(start + 13, Math.min(...ends, part.length)));
  }
  return hooks;
}

let entries = null;

/** Each games.md entry: its slug, the file label and game numbers in its
 *  title, and its body as written. */
export function gameEntries() {
  if (entries) return entries;
  entries = [];
  for (const part of read("docs/showcase/games.md").split(/^(?=### )/m).slice(1)) {
    const title = part.slice(4, part.indexOf("\n")).trim();
    const body = part.slice(part.indexOf("\n") + 1).split(/^## /m)[0];
    const m = /\(([\w-]+), games? ([\d:]+)(?:[–-](\d+))?\)/.exec(title);
    let label, numbers = [];
    if (m) {
      label = m[1];
      let first;
      if (m[2].includes(":")) {
        const [pair, game] = m[2].split(":").map(Number);
        first = pair * 2 + game + 1;
      } else first = +m[2];
      numbers = [first];
      if (m[3]) for (let n = first + 1; n <= +m[3]; n++) numbers.push(n);
    }
    entries.push({ slug: slugify(title), title, label, numbers, body });
  }
  return entries;
}

export function gameEntry({ file, n, slug }) {
  const e = slug ? gameEntries().find((x) => x.slug === slug) : gameEntries().find((x) => x.label === file && x.numbers.includes(n));
  if (!e) throw new Error(`games.md has no entry for ${slug ?? `${file} ${n}`}`);
  return e;
}

// ---- a chapter's source, in order ----------------------------------------

const attr = (src, name) => {
  const m = new RegExp(`\\b${name}=(?:"([^"]*)"|\\{([^}]*)\\})`).exec(src);
  return m ? (m[1] ?? m[2]) : undefined;
};

/** The chapter's pieces in reading order. */
export function segments(source) {
  let text = source.replace(/^---[\s\S]*?\n---\n/, "");
  text = text.replace(/^import .*$/gm, "").replace(/\{\/\*[\s\S]*?\*\/\}/g, "");
  const out = [];
  const TAG = /<(Story|Game|Chart|Clip|Position)\b([\s\S]*?)\/>/g;
  let at = 0;
  const prose = (chunk) => {
    for (const line of chunk.split("\n")) {
      const h = /^##\s+(.*)$/.exec(line);
      if (h) out.push({ kind: "section", title: h[1].trim(), id: slugify(h[1].trim()) });
      else if (!/^#/.test(line)) {
        // Blank lines are kept: they divide the paragraphs.
        const last = out[out.length - 1];
        if (last?.kind === "prose") last.text += `\n${line}`;
        else if (line.trim()) out.push({ kind: "prose", text: line });
      }
    }
  };
  for (const m of text.matchAll(TAG)) {
    prose(text.slice(at, m.index));
    at = m.index + m[0].length;
    const [, kind, a] = m;
    if (kind === "Story") out.push({ kind: "story", slug: attr(a, "slug") });
    else if (kind === "Game") {
      const slug = attr(a, "slug");
      const file = attr(a, "file");
      const n = attr(a, "n");
      const e = gameEntry(slug ? { slug } : { file, n: +n });
      out.push({ kind: "game", key: slug ?? `${file}/${n}`, entry: e.slug, clip: attr(a, "clip") });
    } else if (kind === "Chart") out.push({ kind: "chart", key: attr(a, "title"), title: attr(a, "title") });
    else if (kind === "Clip") out.push({ kind: "clip", key: attr(a, "name") });
    else out.push({ kind: "position", key: attr(a, "fen"), caption: attr(a, "caption") });
  }
  prose(text.slice(at));
  return out;
}

// A paragraph's fingerprint: its first letters and digits, the same whether
// read from the markdown source or from the HTML it renders to (quotes,
// markup and link targets drop out).
const fp = (text) => text.toLowerCase().replace(/[^a-z0-9]+/g, "").slice(0, 80);
export const fingerprintMarkdown = (md) => fp(md.replace(/\[([^\]]*)\]\([^)]*\)/g, "$1").replace(/^\s*(?:[-*]|\d+\.)\s+/, ""));
export const fingerprintHtml = (html) => fp(html.replace(/<[^>]+>/g, "").replace(/&[a-z#0-9]+;/gi, ""));

/** The paragraphs and list items of a run of prose, as markdown. */
function blocks(text) {
  const out = [];
  for (const block of text.split(/\n\s*\n/)) {
    const lines = block.split("\n");
    if (lines.every((l) => !l.trim() || /^\s*(?:[-*]|\d+\.)\s|^\s{2,}\S/.test(l)) && /^\s*(?:[-*]|\d+\.)\s/.test(lines[0])) {
      // A list: one block per item, continuation lines joined to it.
      for (const l of lines) {
        if (/^\s*(?:[-*]|\d+\.)\s/.test(l)) out.push(l);
        else if (l.trim()) out[out.length - 1] += ` ${l.trim()}`;
      }
    } else if (block.trim() && !/^\s*</.test(block)) out.push(block);
  }
  return out;
}

/** Where each term is first met: in a paragraph of the chapter's own prose
 *  (keyed by its fingerprint), in a story's hook, or in a game's entry.
 *  Captions don't count; a term first seen in one is defined at its next
 *  appearance. */
export function plan(source) {
  const terms = glossary();
  const prose = new Map();
  const stories = new Map();
  const games = new Map();
  const seen = new Set();
  const take = (text, into) => {
    for (const t of terms) {
      if (seen.has(t.id) || !termRegex(t).test(text)) continue;
      seen.add(t.id);
      into(t.id);
    }
  };
  const add = (map, key) => (id) => map.set(key, [...(map.get(key) ?? []), id]);
  for (const s of segments(source)) {
    if (s.kind === "prose") for (const b of blocks(s.text)) take(plain(b), add(prose, fingerprintMarkdown(b)));
    else if (s.kind === "story") take(plain(storyHooks().get(s.slug) ?? ""), add(stories, s.slug));
    else if (s.kind === "game") take(plain(gameEntries().find((e) => e.slug === s.entry).body), add(games, s.key));
  }
  return { prose, stories, games };
}

/** The chapter files, by slug from their frontmatter. */
export function chapterSources() {
  const out = new Map();
  for (const f of readdirSync(CHAPTER_DIR).filter((x) => x.endsWith(".mdx")).sort()) {
    const src = readFileSync(path.join(CHAPTER_DIR, f), "utf8");
    const slug = /^slug:\s*(.+)$/m.exec(src)?.[1].trim();
    const n = +(/^n:\s*(\d+)$/m.exec(src)?.[1] ?? 0);
    out.set(slug, { file: f, n, source: src });
  }
  return out;
}

// ---- marking terms in rendered HTML --------------------------------------

const esc = (s) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");

/** The word itself, as a button that opens its definition. */
export const termButton = (id, word) =>
  `<button type="button" class="term" popovertarget="gl-${id}">${esc(word)}</button>`;

/** The definition: a margin note where there is a margin, a note that opens
 *  from the word where there isn't. */
export function glossNote(id, { margin = true } = {}) {
  const t = glossary().find((x) => x.id === id);
  return (
    `<span class="gloss${margin ? "" : " gloss-pop"}" id="gl-${id}" popover="auto" role="note">` +
    `<span class="gloss-t">${esc(t.term)}</span> ${esc(t.def)}` +
    `<button type="button" class="gloss-x" popovertarget="gl-${id}" popovertargetaction="hide" aria-label="Close the note"></button></span>`
  );
}

/** Mark the first use of each term in a piece of rendered HTML: only in
 *  text, never inside a link, code, a heading or a button. */
export function markTerms(html, ids) {
  const todo = glossary().filter((t) => ids.includes(t.id));
  if (!todo.length) return html;
  let skip = 0;
  return html
    .split(/(<[^>]+>)/)
    .map((part) => {
      const tag = /^<(\/?)(a|code|pre|h[1-6]|button|summary)\b/i.exec(part);
      if (tag) { skip += tag[1] ? -1 : 1; return part; }
      if (part.startsWith("<") || skip > 0) return part;
      return markText(part, todo, termButton).join("");
    })
    .join("");
}

/** Split a run of text at the first use of each remaining term, earliest
 *  first, so a term is never matched inside another's mark. Returns the
 *  pieces, with `wrap(id, word)` in place of each use; marked terms leave
 *  `todo`. */
export function markText(text, todo, wrap) {
  const out = [];
  for (;;) {
    let best = null;
    for (const t of todo) {
      const m = termRegex(t).exec(text);
      if (m && (!best || m.index < best.m.index)) best = { t, m };
    }
    if (!best) {
      out.push(text);
      return out;
    }
    out.push(text.slice(0, best.m.index), wrap(best.t.id, best.m[0]));
    text = text.slice(best.m.index + best.m[0].length);
    todo.splice(todo.indexOf(best.t), 1);
  }
}
