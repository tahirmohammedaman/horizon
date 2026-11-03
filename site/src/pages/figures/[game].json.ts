// The record of each game a figure steps through, as a small JSON file the
// figure fetches when the reader scrolls near it, so a chapter of long
// games doesn't carry every position in its HTML.
import type { APIRoute } from "astro";
import { figureData, games } from "../../lib/games";

export function getStaticPaths() {
  return games().flatMap((g) => g.replays.map((r) => ({ params: { game: `${g.label}-${r.number}` } })));
}

export const GET: APIRoute = ({ params }) => {
  const [, label, n] = /^(.*)-(\d+)$/.exec(params.game!)!;
  return new Response(JSON.stringify(figureData(label, +n)), { headers: { "Content-Type": "application/json" } });
};
