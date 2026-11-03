// Markdown from the repo, rendered for the site.
//
// Every link is rewritten from where it points in the repo to where that
// thing lives on the site, because the repo is private (D53):
//   docs/results/X.md      -> /evidence/results/X/   (rendered)
//   docs/results/X         -> /evidence/results/X    (the file, copied)
//   docs/showcase/games.md -> /games/  (and the other showcase pages)
//   a tracked source file  -> /source/<path>/
//   `path` or `path:123` in code, if tracked -> /source/<path>/#L123
//   D44                    -> /decisions/#d44, if that decision is published
// Anything that resolves nowhere is left as a link to /missing/..., which
// the link check after the build reports and fails on.

import path from "node:path";
import { Marked, type Tokens } from "marked";
import { createCssVariablesTheme, createHighlighter } from "shiki";

import { isTracked, redact } from "./repo";
import { publishedDecisions } from "./decisions";

// Code is coloured from the site's own tokens (--code-*, in site.css), so
// it follows the palette and the night copy without a second theme.
const record = createCssVariablesTheme({ name: "record", variablePrefix: "--code-", variableDefaults: {}, fontStyle: true });

export const highlighter = await createHighlighter({
  themes: [record],
  langs: ["cpp", "c", "python", "bash", "shell", "powershell", "json", "typescript", "tsx", "javascript", "html", "css", "cmake", "markdown", "diff", "yaml", "toml", "ini", "text"],
});

const LANG_BY_EXT: Record<string, string> = {
  ".cpp": "cpp", ".h": "cpp", ".hpp": "cpp", ".cc": "cpp", ".c": "c",
  ".py": "python", ".sh": "bash", ".ps1": "powershell", ".json": "json",
  ".ts": "typescript", ".tsx": "tsx", ".js": "javascript", ".mjs": "javascript",
  ".html": "html", ".css": "css", ".cmake": "cmake", ".md": "markdown",
  ".patch": "diff", ".diff": "diff", ".yml": "yaml", ".yaml": "yaml", ".toml": "toml",
};

export function languageOf(file: string): string {
  if (path.basename(file) === "CMakeLists.txt") return "cmake";
  return LANG_BY_EXT[path.extname(file).toLowerCase()] ?? "text";
}

export function highlight(code: string, lang: string): string {
  const known = highlighter.getLoadedLanguages().includes(lang) ? lang : "text";
  return highlighter.codeToHtml(code, { lang: known, theme: "record" });
}

const SHOWCASE_PAGES: Record<string, string> = {
  "docs/showcase/stories.md": "/stories/",
  "docs/showcase/games.md": "/games/",
  "docs/showcase/recordings.md": "/clips/",
  "docs/showcase/decisions.md": "/decisions/",
  "docs/showcase/README.md": "/method/",
  "docs/results/README.md": "/evidence/",
};

/** Where a repo path (with an optional #fragment) lives on the site, or null. */
export function siteHref(repoRel: string): string | null {
  const [file, frag] = repoRel.split("#", 2);
  const hash = frag ? `#${frag}` : "";
  // The results README's method is the Method page's "How every match was
  // run" (R4); its subsections keep their ids there.
  if (file === "docs/results/README.md" && frag) return frag.startsWith("method") ? "/method/#how-every-match-was-run" : `/method/${hash}`;
  if (SHOWCASE_PAGES[file]) return SHOWCASE_PAGES[file] + hash;
  if (file === "docs/showcase/recordings/" || file === "docs/showcase/recordings") return "/clips/";
  if (file.startsWith("docs/showcase/recordings/") && isTracked(file)) return `/evidence/showcase/${file.slice(14)}`;
  if (file.startsWith("docs/results/") && isTracked(file)) {
    const rest = file.slice("docs/results/".length);
    if (rest.endsWith(".md")) return `/evidence/results/${rest.slice(0, -3)}/${hash}`;
    return `/evidence/results/${rest}${hash}`;
  }
  if (file === "docs/results" || file === "docs/results/") return "/evidence/";
  if (file.startsWith("docs/results/") && file.endsWith("/")) return `/evidence/#files-${file.slice(13, -1).replace(/\//g, "-")}`;
  if (!file.startsWith("docs/") && isTracked(file)) {
    sourcesCited.add(file);
    return `/source/${file}/${hash}`;
  }
  return null;
}

/** Source files some page linked to; the /source/ pages are built for these. */
export const sourcesCited = new Set<string>();

// `engine/src/search/search.cpp:761` or `tests/perft_test.cpp`
const CODE_PATH = /^([\w.\-/]+\.[\w]+|CMakeLists\.txt)(?::(\d+))?$/;

function codePathHref(text: string): string | null {
  const m = CODE_PATH.exec(text);
  if (!m || !m[1].includes("/")) return null;
  const href = siteHref(m[1]);
  if (!href) return null;
  return m[2] && href.startsWith("/source/") ? `${href}#L${m[2]}` : href;
}

const DREF = /\bD(\d{1,2})\b/g;

/** Where ledger row n is: its own row of the rendered ledger. */
export const rowHref = (n: number | string) => `/evidence/results/ledger/#row-${n}`;

// "row 85", "rows 74–80", "rows 3–8, 10, 26, 34–38, 41", "rows 63–64 and
// 67–69", "rows 47/48/58". In this project "row N" always means a row of the
// ledger (decisions.md says so); the link check fails on a row that isn't there.
const NUMS = String.raw`\d{1,3}(?:\s*[–\-/]\s*\d{1,3})*`;
const ROWS = new RegExp(String.raw`\b([Rr]ows?\s+)(${NUMS}(?:(?:,\s*(?:and\s+)?|\s+and\s+)${NUMS})*)(?!\d)`, "g");

function linkRowsIn(text: string): string {
  return text.replace(ROWS, (_all, word: string, list: string) => {
    let first = true;
    return list.replace(/\d+/g, (n) => {
      const a = `<a class="rowref" href="${rowHref(n)}">${first ? word : ""}${n}</a>`;
      first = false;
      return a;
    });
  });
}

/** Links the record's references in running text: Dnn to its published
 *  decision, and "row N" to that row of the ledger. Only in text, and not
 *  inside a link, code or a heading. */
export function linkRefs(html: string, opts: { decisions?: boolean; rows?: boolean } = {}): string {
  const known = publishedDecisions();
  let skip = 0;
  return html
    .split(/(<[^>]+>)/)
    .map((part) => {
      const tag = /^<(\/?)(a|code|pre|h[1-6])\b/i.exec(part);
      if (tag) {
        if (/^h/i.test(tag[2])) return part;
        skip += tag[1] ? -1 : 1;
        return part;
      }
      if (part.startsWith("<") || skip > 0) return part;
      let out = part;
      if (opts.rows !== false) out = linkRowsIn(out);
      if (opts.decisions !== false) {
        // Not inside the row links just made.
        out = out
          .split(/(<a [^>]*>.*?<\/a>)/)
          .map((bit) => (bit.startsWith("<a ") ? bit : bit.replace(DREF, (ref, n: string) =>
            known.has(+n) ? `<a class="dref" href="/decisions/#d${n}">${ref}</a>` : ref)))
          .join("");
      }
      return out;
    })
    .join("");
}

// The ledger's rows get their number as an id (#row-85), and every table is
// wrapped so a wide one can scroll sideways on a phone; a table whose first
// column is the ledger's "#" keeps that column pinned while it scrolls.
function shapeTables(html: string, from: string): string {
  if (from === "docs/results/ledger.md") html = html.replace(/<tr>\n<td>(\d+)<\/td>/g, '<tr id="row-$1">\n<td>$1</td>');
  return html.replace(/<table>([\s\S]*?)<\/table>/g, (_t, inner: string) => {
    const head = /<thead>([\s\S]*?)<\/thead>/.exec(inner)?.[1] ?? "";
    const cols = (head.match(/<th[\s>]/g) ?? []).length;
    const pin = /^\s*<tr>\s*<th[^>]*>#<\/th>/.test(head);
    const cls = ["table-wrap", cols >= 5 ? "many" : "", pin ? "pin" : ""].filter(Boolean).join(" ");
    // A table whose first header cell is empty labels its rows in the first
    // column: those cells become row headers, so every value has a header.
    if (/^\s*<tr>\s*<th[^>]*><\/th>/.test(head)) {
      inner = inner
        .replace(/(<thead>\s*<tr>\s*<th[^>]*>)<\/th>/, '$1<span class="sr">Item</span></th>')
        .replace(/<tr>\n<td>([\s\S]*?)<\/td>/g, (_r, cell: string) => `<tr>\n<th scope="row">${cell}</th>`);
    }
    // The ledger's tables: every value carries its column's name, for the
    // stacked rows a phone shows.
    if (pin) {
      const names = [...head.matchAll(/<th[^>]*>([\s\S]*?)<\/th>/g)].map((m) => m[1].replace(/<[^>]+>/g, "").trim());
      inner = inner.replace(/<tr([^>]*)>([\s\S]*?)<\/tr>/g, (row, attrs: string, cells: string) => {
        if (!cells.includes("<td")) return row;
        let i = 0;
        return `<tr${attrs}>${cells.replace(/<td(?=[\s>])/g, () => { const n = names[i++]; return n && i > 1 ? `<td data-l="${escapeHtml(n)}"` : "<td"; })}</tr>`;
      });
    }
    // A value and its unit or error bar stay on one line: "+552.1 ± 46.0", "4171 s".
    inner = inner.replace(/(\d) ± (\d)/g, "$1\u00a0±\u00a0$2").replace(/(\d) (ms|s|min|h|KB|MB|GB)\b/g, "$1\u00a0$2");
    const hint = cols >= 5 ? `<p class="table-hint" aria-hidden="true">${cols} columns · scroll sideways</p>` : "";
    return `${hint}<div class="${cls}"><table>${inner}</table></div>`;
  });
}

/** Heading ids as GitHub makes them, so links written for the repo work. */
export function anchorId(text: string): string {
  return text
    .replace(/<[^>]+>/g, "")
    .toLowerCase()
    .replace(/[^\p{L}\p{N}\s_-]/gu, "")
    .replace(/\s/g, "-");
}

const escapeHtml = (s: string) =>
  s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");

export interface RenderOptions {
  /** The repo file the markdown came from, for resolving relative links. */
  from: string;
  /** Link Dnn mentions to the decisions page. */
  decisions?: boolean;
}

/** Straight quotes to curly ones. A quote opens after a space, a bracket
 *  or a dash (or at the start of a run of text) when a word follows it;
 *  otherwise it closes, so a quote just after a code span closes, and
 *  "packed.h's" keeps its apostrophe. */
export function curl(text: string): string {
  // A cell holding only " is a ditto mark (the ledger's "as above").
  if (/^\s*["']\s*$/.test(text)) return text;
  return text
    .replace(/(^|[\s(\[{—–/])"(?=[^\s.,;:!?)\]])/g, "$1“")
    .replace(/"/g, "”")
    .replace(/(^|[\s(\[{—–/])'(?=\w)(?!(?:s|t|re|ve|ll|d|m)\b)/g, "$1‘")
    .replace(/'/g, "’");
}

export function render(markdown: string, opts: RenderOptions): string {
  const fromDir = path.posix.dirname(opts.from);
  let linkDepth = 0;
  const marked = new Marked({ gfm: true });
  // Typographic quotes in running text, as the chapters get from MDX: a
  // quote opens after a space or an opening bracket and closes otherwise.
  // Code, links' targets and raw HTML are other token types, left alone.
  marked.use({
    walkTokens(token) {
      if (token.type !== "text" || "tokens" in token && token.tokens?.length) return;
      token.text = curl(token.text);
    },
  });
  marked.use({
    renderer: {
      link(this: any, token: Tokens.Link) {
        linkDepth++;
        const inner = this.parser.parseInline(token.tokens);
        linkDepth--;
        let href = token.href;
        if (!/^(https?:|mailto:|#|\/)/.test(href)) {
          const target = path.posix.normalize(path.posix.join(fromDir, href));
          href = siteHref(target) ?? `/missing/${target}`;
        }
        const title = token.title ? ` title="${escapeHtml(token.title)}"` : "";
        return `<a href="${escapeHtml(href)}"${title}>${inner}</a>`;
      },
      codespan(token: Tokens.Codespan) {
        const raw = token.text.replace(/&amp;/g, "&").replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, '"').replace(/&#39;/g, "'");
        const code = `<code>${escapeHtml(raw)}</code>`;
        const href = linkDepth === 0 ? codePathHref(raw) : null;
        return href ? `<a class="src" href="${escapeHtml(href)}">${code}</a>` : code;
      },
      code(token: Tokens.Code) {
        return highlight(token.text, token.lang || "text");
      },
      heading(this: any, token: Tokens.Heading) {
        const inner = this.parser.parseInline(token.tokens);
        const id = anchorId(token.text);
        return `<h${token.depth} id="${id}">${inner}</h${token.depth}>\n`;
      },
    },
  });
  const html = marked.parse(redact(markdown), { async: false }) as string;
  return linkRefs(shapeTables(html, opts.from), { decisions: opts.decisions });
}

/** One line of inline markdown, no paragraph around it. */
export function renderInline(markdown: string, opts: RenderOptions): string {
  const html = render(markdown, opts).trim();
  return html.replace(/^<p>([\s\S]*)<\/p>$/, "$1");
}
