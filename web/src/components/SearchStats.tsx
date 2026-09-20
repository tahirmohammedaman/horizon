// What the search is doing right now: depth, nodes, speed, table fill, and
// the principal variation.
//
// The PV is printed as the engine sent it -- UCI move strings, not SAN.
// Turning it into SAN would mean replaying it, and replaying it means knowing
// the rules (D5). The engine does not currently offer SAN for a line it has
// not played, and inventing one here is exactly the drift D5 forbids.

import type { SearchInfo } from "../api/types";

interface Props {
  info: SearchInfo | null;
  title: string;
}

function compact(n: number): string {
  if (n >= 1e9) return `${(n / 1e9).toFixed(2)}G`;
  if (n >= 1e6) return `${(n / 1e6).toFixed(2)}M`;
  if (n >= 1e3) return `${(n / 1e3).toFixed(1)}k`;
  return String(n);
}

function scoreText(info: SearchInfo): string {
  if (info.mate !== null) return `mate in ${Math.abs(info.mate)}`;
  if (info.scoreCp === null) return "—";
  return `${info.scoreCp > 0 ? "+" : ""}${(info.scoreCp / 100).toFixed(2)}`;
}

export function SearchStats({ info, title }: Props) {
  return (
    <div className="stats">
      <h3>{title}</h3>
      {info === null ? (
        <p className="muted">not searching</p>
      ) : (
        <>
          <dl>
            <div>
              <dt>depth</dt>
              <dd>
                {info.depth}
                {info.seldepth > info.depth ? `/${info.seldepth}` : ""}
              </dd>
            </div>
            <div>
              <dt>score</dt>
              <dd>{scoreText(info)}</dd>
            </div>
            <div>
              <dt>nodes</dt>
              <dd>{compact(info.nodes)}</dd>
            </div>
            <div>
              <dt>nps</dt>
              <dd>{compact(info.nps)}</dd>
            </div>
            <div>
              <dt>hash</dt>
              <dd>{(info.hashfull / 10).toFixed(1)}%</dd>
            </div>
            <div>
              <dt>time</dt>
              <dd>{(info.timeMs / 1000).toFixed(2)}s</dd>
            </div>
          </dl>
          <p className="pv" title="principal variation, in UCI notation">
            {info.pv.length ? info.pv.join(" ") : "—"}
          </p>
        </>
      )}
    </div>
  );
}
