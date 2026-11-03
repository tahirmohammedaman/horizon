// The games: docs/showcase/games.md, one entry per "### ". Each entry is
// rendered as written; the site adds a board (the game's final position,
// as the engine recorded it) and a link into the replay page, which
// site/scripts/make-replays.sh builds from the same games files.

import { read, slugify } from "./repo";
import { curl, render, renderInline } from "./markdown";

export interface GameEntry {
  slug: string;
  title: string;
  section: string;
  body: string;
  /** The games-file label and game numbers named in the title, if any. */
  label?: string;
  numbers: number[];
  /** Links into the site's replay page, one per game. */
  replays: { number: number; href: string }[];
  /** The position to draw: the last game's final position, or one given here. */
  fen?: string;
  /** The entry's "For the fan" line, rendered inline, if it has one. */
  fan?: string;
}

/** One move of a recorded game, as the engines played it. */
export interface Ply {
  /** The move as games.md writes it (SAN, by hand), or the record's long algebraic. */
  san: string;
  /** From-square and to-square, from the record (uci). */
  uci: string;
  /** The position after the move. */
  fen: string;
  /** Who chose it: "book", or the engine's name as the record has it. */
  mover: string;
  /** The mover's score in centipawns from White's side (±10000 is mate), or null for book moves. */
  score: number | null;
  /** The depth the mover's search reached (0 for a book move). */
  depth: number;
}

export interface GameSection {
  title: string;
  intro: string;
  games: GameEntry[];
}

const FROM = "docs/showcase/games.md";

/** Positions for entries that are not games from a match file. */
const POSITIONS: Record<string, string> = {
  // White Ka8, Rb1; Black Ke4; White to move (the hardest rook ending)
  "mate-in-16-not-one-move-wasted-playout-hardest45": "K7/8/8/8/4k3/8/8/1R6 w - - 0 1",
  // the position of cmp-clock 56:1, as the fixed engine was given it
  "the-same-rook-after-the-fix-the-position-of-cmp-clock-561": "8/8/7r/3K4/8/8/8/7k w - - 0 1",
};

interface Replayed {
  label: string;
  number: number;
  fens: string[];
  uci: string[];
  san: string[];
  evals: (number | null)[];
  movers: string[];
  /** The mover's search depth per ply (0 for a book move). */
  depths: number[];
  white: string;
  black: string;
  result: string;
}

let replayCache: Replayed[] | null = null;
const goCache = new Map<string, string>();

/** The games in the replay page, read back from its embedded data. */
function replayed(): Replayed[] {
  if (!replayCache) {
    const html = read("docs/showcase/replays/games.html");
    const m = /<script id="match-data" type="application\/json">([\s\S]*?)<\/script>/.exec(html);
    if (!m) throw new Error("games.html: no match data");
    // export_games.py escapes "</" as "<\/" inside the script tag.
    const data = JSON.parse(m[1].split("<\/").join("</"));
    for (const match of data.matches) goCache.set(match.label, match.go ?? "");
    replayCache = data.matches.flatMap((match: any) =>
      match.highlights.map((g: any) => ({
        label: match.label, number: g.number, fens: g.fens, uci: g.uci, san: g.san,
        evals: g.evals, movers: g.movers, depths: g.depths ?? [], white: g.white, black: g.black, result: g.result,
      })),
    );
  }
  return replayCache!;
}

// "(20k, game 599)", "(sprt, games 1339–1340)", "(cmp-clock, game 56:1)"
const REF = /\(([\w-]+), games? ([\d:]+)(?:[–-](\d+))?\)/;

function parseRef(title: string): { label?: string; numbers: number[] } {
  const m = REF.exec(title);
  if (!m) return { numbers: [] };
  let first: number;
  if (m[2].includes(":")) {
    // pair:game, as the harness numbers them (both from 0 for the pair)
    const [pair, game] = m[2].split(":").map(Number);
    first = pair * 2 + game + 1;
  } else first = +m[2];
  const numbers = [first];
  if (m[3]) for (let n = first + 1; n <= +m[3]; n++) numbers.push(n);
  return { label: m[1], numbers };
}

let cache: GameSection[] | null = null;

export function gameSections(): GameSection[] {
  if (cache) return cache;
  const text = read(FROM);
  const sections: GameSection[] = [];
  let current: GameSection = { title: "", intro: "", games: [] };
  const pieces = text.split(/^(?=##+ )/m);
  // Before the first "## ": the page's own introduction (file legend).
  const preamble = pieces[0].replace(/^# .*\n/, "").replace(/\n---\s*$/, "").trim();
  current.intro = render(preamble, { from: FROM });
  sections.push(current);
  for (const part of pieces.slice(1)) {
    const head = /^(##+) (.*)$/m.exec(part)!;
    const body = part.slice(part.indexOf("\n") + 1).replace(/\n---\s*$/, "").trim();
    if (head[1] === "##") {
      current = { title: curl(head[2].trim()), intro: render(body, { from: FROM }), games: [] };
      sections.push(current);
      continue;
    }
    const title = head[2].trim();
    const slug = slugify(title);
    const ref = parseRef(title);
    const replays: GameEntry["replays"] = [];
    let fen: string | undefined = POSITIONS[slug];
    for (const n of ref.numbers) {
      const hit = replayed().find((r) => r.label === ref.label && r.number === n);
      if (!hit) continue;
      replays.push({ number: n, href: `/replays/games.html#${ref.label}/game-${n}` });
      fen = hit.fens[hit.fens.length - 1];
    }
    const fanLine = /^- \*\*For the fan:\*\* ([\s\S]*?)(?=\n- |(?![\s\S]))/m.exec(body);
    const fan = fanLine ? renderInline(fanLine[1].replace(/\s*\n\s*/g, " "), { from: FROM }) : undefined;
    current.games.push({ slug, title: curl(title), section: current.title, body: render(body, { from: FROM }), ...ref, replays, fen, fan });
  }
  cache = sections;
  return sections;
}

export const games = () => gameSections().flatMap((s) => s.games);

/** A game by its file label and number, as chapters place them. */
export function game(label: string, number: number): GameEntry {
  const g = games().find((x) => x.label === label && x.numbers.includes(number));
  if (!g) throw new Error(`games.md has no game ${label} ${number}`);
  return g;
}

export function gameBySlug(slug: string): GameEntry {
  const g = games().find((x) => x.slug === slug);
  if (!g) throw new Error(`games.md has no entry ${slug} (known: ${games().map((x) => x.slug).join(", ")})`);
  return g;
}

/** The moves the entry writes out by hand: the book in backticks after "The
 *  book:", then the paragraph that starts with a move number. Only reading
 *  text; nothing here knows what a legal move is (D5). */
function writtenMoves(body: string): string[] {
  const book = /The book:\s*`([^`]+)`/.exec(body)?.[1] ?? "";
  const line = /^\d+\.\S[^\n]*(?:\n(?!\n|- )[^\n]*)*/m.exec(body)?.[0] ?? "";
  return `${book} ${line}`
    .replace(/[*`]/g, "")
    .split(/\s+/)
    .map((t) => t.replace(/^\d+\.(\.\.)?/, ""))
    .filter((t) => /^[KQRBNa-hO]/.test(t));
}

/** How a match was played, in words, from its go command in the record. */
export function conditions(label: string): string {
  replayed();
  const go = goCache.get(label) ?? "";
  const n = (s: string) => Number(s).toLocaleString("en-US");
  let m;
  if ((m = /^go nodes (\d+)/.exec(go))) return `${n(m[1])} nodes a move`;
  if ((m = /^go movetime (\d+)/.exec(go))) return `${n(m[1])} ms a move`;
  if ((m = /^go depth (\d+)/.exec(go))) return `depth ${m[1]}`;
  if ((m = /^datagen nodes (\d+)/.exec(go))) return `self-play, ${n(m[1])} nodes a move`;
  if ((m = /^clock (\d+)\+(\d+)/.exec(go))) return `${+m[1] / 1000} s + ${+m[2] / 1000} s a game`;
  return "";
}

/** The engines' names as the site writes them, and the ink that marks them. */
export const engineName = (m: string) => (m === "Classic" ? "HorizonClassic" : /^gen\d$/.test(m) ? `HorizonNN ${m}` : m);
export const engineInk = (m: string) => (m === "Classic" ? "classic" : /^gen\d$/.test(m) ? "nn" : "");

/** One game as a figure steps through it: the positions, the moves as the
 *  reader sees them, and each mover's recorded score. */
export function figureData(label: string, number: number) {
  const rec = plies(label, number);
  const label_ = (i: number) => `${Math.floor(i / 2) + 1}${i % 2 ? "…" : "."}${rec.plies[i].san}`;
  return {
    start: rec.start,
    white: rec.white,
    black: rec.black,
    result: rec.result,
    plies: rec.plies.map((p, i) => ({ uci: p.uci, fen: p.fen, mover: p.mover, score: p.score, depth: p.depth, label: label_(i) })),
  };
}

/** Every move of one game, for a figure that steps through it. */
export function plies(label: string, number: number): { plies: Ply[]; start: string; white: string; black: string; result: string } {
  const g = game(label, number);
  const r = replayed().find((x) => x.label === label && x.number === number);
  if (!r) throw new Error(`games.html has no game ${label} ${number}`);
  const raw = read(FROM).split(/^### /m).find((part) => slugify(part.slice(0, part.indexOf("\n"))) === g.slug) ?? "";
  const written = writtenMoves(raw);
  const san = written.length === r.uci.length ? written : r.san;
  return {
    start: r.fens[0],
    white: r.white,
    black: r.black,
    result: r.result,
    plies: r.uci.map((uci, i) => ({ san: san[i], uci, fen: r.fens[i + 1], mover: r.movers[i], score: r.evals[i], depth: r.depths[i] ?? 0 })),
  };
}
