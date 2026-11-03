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
import { createHighlighter } from "shiki";

import { isTracked, redact } from "./repo";
import { publishedDecisions } from "./decisions";

export const highlighter = await createHighlighter({
  themes: ["github-light", "github-dark"],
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
  return highlighter.codeToHtml(code, {
    lang: known,
    themes: { light: "github-light", dark: "github-dark" },
    defaultColor: false,
  });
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

function linkDecisions(html: string): string {
  const known = publishedDecisions();
  // Only in text, and not inside a link, code or a heading's id.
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
      return part.replace(DREF, (ref, n: string) =>
        known.has(+n) ? `<a class="dref" href="/decisions/#d${n}">${ref}</a>` : ref,
      );
    })
    .join("");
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

export function render(markdown: string, opts: RenderOptions): string {
  const fromDir = path.posix.dirname(opts.from);
  let linkDepth = 0;
  const marked = new Marked({ gfm: true });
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
  return opts.decisions === false ? html : linkDecisions(html);
}

/** One line of inline markdown, no paragraph around it. */
export function renderInline(markdown: string, opts: RenderOptions): string {
  const html = render(markdown, opts).trim();
  return html.replace(/^<p>([\s\S]*)<\/p>$/, "$1");
}
