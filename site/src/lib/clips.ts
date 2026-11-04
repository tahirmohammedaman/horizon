// The clips: the table in docs/showcase/recordings.md (D47). The web-size
// mp4 and its last-frame poster (1920 and 960 wide) are made by
// scripts/encode-clips.sh into public/media/ (outside git); a clip with no
// encoded mp4 shows as its description, with its source cast, which is
// tracked and always there.

import { existsSync } from "node:fs";
import path from "node:path";

import { read, redact, trackedFiles } from "./repo";
import { renderInline } from "./markdown";

export interface Clip {
  date: string;
  name: string;
  length: string;
  what: string;
  command: string;
  /** /evidence/showcase/recordings/<file>.cast.gz, or null if none is tracked. */
  cast: string | null;
  video: string | null;
  /** The last frame, 1920 wide, and a 960-wide copy for phones. */
  poster: string | null;
  posterSmall: string | null;
}

const FROM = "docs/showcase/recordings.md";
const MEDIA = path.resolve("public", "media");

let cache: Clip[] | null = null;

export function clips(): Clip[] {
  if (cache) return cache;
  const casts = [...trackedFiles()].filter((f) => f.startsWith("docs/showcase/recordings/") && f.endsWith(".cast.gz"));
  cache = read(FROM)
    .split("\n")
    .filter((line) => /^\| 20\d\d-\d\d-\d\d \|/.test(line))
    .map((line) => {
      const cells = line.slice(1, -1).split(" | ").map((c) => c.trim());
      const [date, nameCell, length, what, ...command] = cells;
      const name = nameCell.replace(/`/g, "");
      const cast = casts.find((f) => f.endsWith(`-${name}.cast.gz`));
      const has = (ext: string) => existsSync(path.join(MEDIA, `${name}.${ext}`));
      return {
        date,
        name,
        length,
        what: renderInline(what, { from: FROM }),
        command: redact(command.join(" | ").replace(/`/g, "")),
        cast: cast ? `/evidence/showcase/recordings/${path.basename(cast)}` : null,
        video: has("mp4") ? `/media/${name}.mp4` : null,
        poster: has("jpg") ? `/media/${name}.jpg` : null,
        posterSmall: existsSync(path.join(MEDIA, `${name}-960.jpg`)) ? `/media/${name}-960.jpg` : null,
      };
    });
  return cache;
}

export function clip(name: string): Clip {
  const c = clips().find((x) => x.name === name);
  if (!c) throw new Error(`recordings.md has no clip ${name}`);
  return c;
}
