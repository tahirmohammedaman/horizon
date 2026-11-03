# The showcase site

The public site (D53): Astro 7, static, built locally and uploaded by hand
(G22). The plan, with every chapter's stories, games and clips, is
[`docs/showcase/site-plan.md`](../docs/showcase/site-plan.md).

## Build

Node 22 (`.node-version`; with fnm, `fnm use` in this folder). `web/` stays
on node 20.

```bash
npm install
npm run build      # copy the evidence, build to dist/, then check every link
npm run preview    # serve dist/ on http://localhost:4321
npm run dev        # live reload while writing a chapter
```

`npm run build` fails if any link on any page doesn't resolve (including
`#fragments` on site pages) or if any page still holds a local path.

## Where things come from

One source of truth: the site reads the repo at build time and adds no
claims of its own.

| on the site | read from |
|---|---|
| stories (`<Story slug>`) | `docs/showcase/stories.md`, split at each `### `; slug from the title |
| games (`<Game file n>`), `/games/` | `docs/showcase/games.md`; boards and replays from `docs/showcase/replays/games.html` |
| clips (`<Clip name>`), `/clips/` | the table in `docs/showcase/recordings.md`; mp4 and poster from `public/media/` |
| `/decisions/` | `docs/showcase/decisions.md` (the cited entries of the decision log, tidied) |
| `/evidence/` | tracked files under `docs/results/`: markdown rendered, everything else copied |
| `/source/<path>/` | every tracked source file a page cites in backticks (`path` or `path:line`) |
| chapters | `src/chapters/NN-*.mdx`: connecting prose and placed components only |

Links written for the repo are rewritten (`src/lib/markdown.ts`):
`../results/X.md` becomes `/evidence/results/X/`, `Dnn` becomes
`/decisions/#dnn` when that decision is published, and so on.
`scripts/copy-evidence.mjs` copies only tracked files and redacts local
paths in the copies (`src/lib/repo.ts`), never in the originals.

## Scripts

- `scripts/make-replays.sh` (WSL): rebuilds `docs/showcase/replays/games.html`,
  the replay page holding every game in `games.md`, from the archived games
  files. Rerun it when `games.md` gains a game; add the game's number to its
  list.
- `scripts/copy-evidence.mjs`, `scripts/check-links.mjs`: run by `npm run build`.
- `scripts/encode-clips.sh` (G22): web-size mp4s and last-frame posters into
  `public/media/` (gitignored). Until then each clip shows as a titled frame.
