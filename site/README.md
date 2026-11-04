# The showcase site

The public site (D53): Astro 7, static, built locally and uploaded by hand
(G22). The plan, with every chapter's stories, games and clips, is
[`docs/showcase/site-plan.md`](../docs/showcase/site-plan.md).

## Build

Node 22 (`.node-version`; with fnm, `fnm use` in this folder, or load fnm
with `--use-on-cd` in your shell profile) and pnpm. Every script stops with
a clear message on an older node.

```bash
pnpm install
pnpm start         # build, check every link, then open http://localhost:4321
pnpm build         # copy the evidence, build to dist/, then check every link
pnpm preview       # serve the last build
pnpm dev           # live reload while writing a chapter
```

`pnpm build` fails if any link on any page doesn't resolve (including
`#fragments` on site pages), if any page still holds a local path, or if a
page shows a character none of the three fonts has.

## Where things come from

One source of truth: the site reads the repo at build time and adds no
claims of its own.

| on the site | read from |
|---|---|
| stories (`<Story slug>`) | `docs/showcase/stories.md`, split at each `### `; slug from the title |
| games (`<Game file n>`), `/games/` | `docs/showcase/games.md`; boards and replays from `docs/showcase/replays/games.html` |
| clips (`<Clip name>`), `/clips/` | the table in `docs/showcase/recordings.md`; mp4 and still from `public/media/` (`scripts/encode-clips.sh`) |
| `/decisions/` | `docs/showcase/decisions.md` (the cited entries of the decision log, tidied), grouped under its `## ` themes; a new entry goes under its theme |
| `/evidence/` | tracked files under `docs/results/`: markdown rendered, everything else copied |
| `/source/<path>/` | every tracked source file a page cites in backticks (`path` or `path:line`) |
| chapters | `src/chapters/NN-*.mdx`: connecting prose and placed components only |

Links written for the repo are rewritten (`src/lib/markdown.ts`):
`../results/X.md` becomes `/evidence/results/X/`, `Dnn` becomes
`/decisions/#dnn` when that decision is published, "row N" (or "rows
74–80, 85") becomes `/evidence/results/ledger/#row-N`, and so on. The
ledger's rows get those ids when it is rendered; the link check fails on a
row, decision or fragment that isn't there. "Cited in" lists come from an
index of every link on the site (`citations()` in `src/lib/evidence.ts`).
`scripts/copy-evidence.mjs` copies only tracked files and redacts local
paths in the copies (`src/lib/repo.ts`), with either slash, never in the originals.

## Scripts

- `scripts/make-replays.sh` (WSL): rebuilds `docs/showcase/replays/games.html`,
  the replay page holding every game in `games.md`, from the archived games
  files. Rerun it when `games.md` gains a game; add the game's number to its
  list.
- `scripts/need-node.mjs`, `scripts/copy-evidence.mjs`,
  `scripts/check-links.mjs`, `scripts/check-glyphs.mjs`: run by `pnpm build`.
- `scripts/subset-fonts.py` (Python, fonttools): cuts `src/fonts/*.woff2`
  from the upstream variable fonts. Not part of the build; its output is
  committed. When `check-glyphs` names a missing character, add it to
  `EXTRAS` and run the script (setup in its header).
- `scripts/encode-clips.sh` (Git Bash or WSL; the Windows ffmpeg from
  winget `Gyan.FFmpeg`): every row of `recordings.md`, from its 1440p
  master in `%USERPROFILE%\Videos\horizon\` (or `HORIZON_MEDIA_DIR`), to
  `public/media/<name>.mp4` (1080p H.264, CRF 24, `+faststart`, no audio)
  and the last frame as `<name>.jpg` and `<name>-960.jpg`. Gitignored, so
  **run it before `pnpm build` on any machine that deploys.** It skips
  clips already encoded (a new clip is one re-run; `--force` redoes all),
  re-encodes at CRF +2 any file over Cloudflare Pages' 25 MiB, and lists
  rows with no master; those show on the site as a titled slip with the
  source cast. `Clip.astro` sets the still as the video's `poster` only
  as it comes within a screen of view; a `poster` in the markup is fetched
  at once (chapter 7 has 16 clips).
