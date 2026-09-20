// The move list, in SAN, numbered.
//
// The SAN comes from the engine with the legal move list, so the names here
// are the same ones that go into the PGN. Nothing is derived.

import { useEffect, useRef } from "react";

import type { PlayedMove } from "../api/types";

interface Props {
  history: PlayedMove[];
  /** True when the position the game started from had Black to move. */
  blackFirst?: boolean;
  firstMoveNumber?: number;
}

export function MoveList({ history, blackFirst = false, firstMoveNumber = 1 }: Props) {
  const end = useRef<HTMLDivElement>(null);

  useEffect(() => {
    end.current?.scrollIntoView({ block: "end" });
  }, [history.length]);

  const rows: { number: number; white?: PlayedMove; black?: PlayedMove }[] = [];
  let index = 0;
  let number = firstMoveNumber;

  if (blackFirst && history.length) {
    rows.push({ number, black: history[0] });
    index = 1;
    number += 1;
  }

  while (index < history.length) {
    rows.push({ number, white: history[index], black: history[index + 1] });
    index += 2;
    number += 1;
  }

  return (
    <div className="movelist">
      <table>
        <tbody>
          {rows.map((row) => (
            <tr key={row.number}>
              <td className="num">{row.number}.</td>
              <td title={row.white ? tooltip(row.white) : undefined}>{row.white?.san ?? ""}</td>
              <td title={row.black ? tooltip(row.black) : undefined}>{row.black?.san ?? ""}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <div ref={end} />
    </div>
  );
}

function tooltip(move: PlayedMove): string {
  const parts = [move.uci];
  if (move.mate !== null) parts.push(`mate in ${Math.abs(move.mate)}`);
  else if (move.scoreCp !== null) parts.push(`${(move.scoreCp / 100).toFixed(2)}`);
  if (move.depth) parts.push(`depth ${move.depth}`);
  if (move.timeMs) parts.push(`${(move.timeMs / 1000).toFixed(2)}s`);
  return parts.join(" · ");
}
