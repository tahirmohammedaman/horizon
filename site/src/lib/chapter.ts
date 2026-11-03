// A chapter's apparatus, worked out from its source before it renders: the
// figure numbers (Fig. 9.1), the contents rail, the reference marks for the
// stories' evidence, and where each glossary term is first defined. The
// components ask for their own entry by the page they are on, so the same
// component on the Stories or Games page carries none of it.

import { chapterSources, gameEntry, plan, segments } from "./chapter-core.mjs";
import { story } from "./stories";
import { curl } from "./markdown";

export type FigureKind = "chart" | "game" | "clip" | "position";

export interface Figure {
  kind: FigureKind;
  key: string;
  /** "9.1" */
  no: string;
  id: string;
  title: string;
  /** A game's games.md entry (its slug); a game's clip, by name. */
  entry?: string;
  clip?: string;
}

export interface RailItem {
  kind: "section" | "story" | "figure";
  href: string;
  label: string;
  no?: string;
}

export interface ChapterPlan {
  slug: string;
  n: number;
  figures: Figure[];
  rail: RailItem[];
  /** Each story's reference mark for its evidence: a, b, c… */
  marks: Map<string, string>;
  /** Terms to define: by paragraph fingerprint in the prose, by story slug,
   *  by game key. */
  terms: { prose: Map<string, string[]>; stories: Map<string, string[]>; games: Map<string, string[]> };
  counts: { stories: number; games: number; figures: number };
}

const cache = new Map<string, ChapterPlan>();

/** A games.md title without its file reference: "Thirteen moves (20k, game
 *  599): gen0 sacrifices…" reads "Thirteen moves: gen0 sacrifices…". */
export const figureTitle = (title: string) =>
  title.replace(/\s*\([^)]*\)\s*$/, "").replace(/\s*\([^)]*\)(:)/, "$1");

const letter = (i: number) => (i < 26 ? String.fromCharCode(97 + i) : letter(Math.floor(i / 26) - 1) + letter(i % 26));

export function chapterPlan(slug: string): ChapterPlan {
  const hit = cache.get(slug);
  if (hit) return hit;
  const src = chapterSources().get(slug);
  if (!src) throw new Error(`no chapter ${slug}`);
  const figures: Figure[] = [];
  const rail: RailItem[] = [];
  const marks = new Map<string, string>();
  let games = 0;
  for (const s of segments(src.source)) {
    if (s.kind === "section") rail.push({ kind: "section", href: `#${s.id}`, label: s.title });
    else if (s.kind === "story") {
      marks.set(s.slug, letter(marks.size));
      rail.push({ kind: "story", href: `#${s.slug}`, label: story(s.slug).title });
    } else if (s.kind !== "prose") {
      const no = `${src.n}.${figures.length + 1}`;
      const id = `fig-${src.n}-${figures.length + 1}`;
      let title = "";
      if (s.kind === "game") {
        games++;
        title = curl(figureTitle(gameEntry({ slug: s.entry }).title));
      } else if (s.kind === "chart") title = s.title;
      figures.push({ kind: s.kind, key: s.key, no, id, title, entry: s.entry, clip: s.clip });
      // Every numbered figure is in the rail, so its numbers never skip:
      // games and charts by title, a clip as the recording it is, a
      // position by the first sentence of its caption.
      const label = s.kind === "clip" ? `Recording: ${s.key}`
        : s.kind === "position" ? (s.caption ?? "A position").split(/(?<=[.:;])\s/)[0].replace(/[.:;]$/, "")
        : title;
      rail.push({ kind: "figure", href: `#${id}`, label, no });
    }
  }
  const p: ChapterPlan = {
    slug,
    n: src.n,
    figures,
    rail,
    marks,
    terms: plan(src.source),
    counts: { stories: marks.size, games, figures: figures.length },
  };
  cache.set(slug, p);
  return p;
}

/** The plan of the chapter this page is, or null on any other page. */
export function planFor(url: URL): ChapterPlan | null {
  const m = /^\/chapters\/([^/]+)\/?$/.exec(url.pathname);
  return m && chapterSources().has(m[1]) ? chapterPlan(m[1]) : null;
}

export function figureFor(url: URL, kind: FigureKind, key: string): Figure | undefined {
  return planFor(url)?.figures.find((f) => f.kind === kind && f.key === key);
}

/** A place in a chapter where something is told. */
export interface Told {
  n: number;
  slug: string;
  href: string;
  /** The figure number there, for games and clips. */
  no?: string;
}

let toldCache: { stories: Map<string, Told[]>; games: Map<string, Told[]>; clips: Map<string, Told[]> } | null = null;

/** Where each story, games.md entry and clip is told in the chapters, in
 *  reading order: so the Stories, Games and Clips pages can point back into
 *  the chapters. A game's clip is told inside that game's figure. */
export function whereTold() {
  if (toldCache) return toldCache;
  const out = { stories: new Map<string, Told[]>(), games: new Map<string, Told[]>(), clips: new Map<string, Told[]>() };
  const add = (m: Map<string, Told[]>, key: string, t: Told) => {
    const list = m.get(key) ?? [];
    if (!list.some((x) => x.n === t.n)) list.push(t);
    m.set(key, list);
  };
  const sources = [...chapterSources().entries()].sort((a, b) => a[1].n - b[1].n);
  for (const [slug] of sources) {
    const p = chapterPlan(slug);
    const base = `/chapters/${slug}/`;
    for (const key of p.marks.keys()) add(out.stories, key, { n: p.n, slug, href: `${base}#${key}` });
    for (const f of p.figures) {
      const t = { n: p.n, slug, href: `${base}#${f.id}`, no: f.no };
      if (f.kind === "game" && f.entry) add(out.games, f.entry, t);
      if (f.kind === "clip") add(out.clips, f.key, t);
      if (f.kind === "game" && f.clip) add(out.clips, f.clip, t);
    }
  }
  toldCache = out;
  return out;
}
