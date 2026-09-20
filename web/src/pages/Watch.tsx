// Watch: the engine against itself, with both searches on screen.
//
// The page that makes the engine legible. Two processes, each with its own
// transposition table, and the eval bar following whichever one is thinking
// -- so a disagreement between the two sides' scores is visible, which is
// the interesting thing to watch for.

import { useEffect, useState } from "react";

import { api } from "../api/client";
import type { Color, EngineCatalogue } from "../api/types";
import { useGame } from "../api/useGame";
import { Board } from "../board/Board";
import { EvalBar } from "../components/EvalBar";
import { MoveList } from "../components/MoveList";
import { SearchStats } from "../components/SearchStats";

export function Watch() {
  const game = useGame();
  const [level, setLevel] = useState(4);
  const [catalogue, setCatalogue] = useState<EngineCatalogue | null>(null);

  useEffect(() => {
    api.engines().then(setCatalogue).catch(() => undefined);
  }, []);

  const state = game.state;

  // Whichever side last said something, remembered together with *which*
  // side it was: the score is from that side's point of view, and the eval
  // bar needs both halves to put it the right way up.
  const searchedBy: Color =
    state?.engineToMove && game.info[state.sideToMove]
      ? state.sideToMove
      : game.info.black
        ? "black"
        : "white";
  const shown = state ? (game.info[searchedBy] ?? null) : null;

  return (
    <div className="page">
      <aside className="panel">
        <h2>Self-play</h2>

        <label>
          Level
          <select value={level} onChange={(e) => setLevel(Number(e.target.value))}>
            {(catalogue?.levels ?? []).map((row) => (
              <option key={row.level} value={row.level}>
                {row.level} — {row.nodes.toLocaleString()} nodes
              </option>
            ))}
          </select>
        </label>

        <button className="primary" onClick={() => game.start({ mode: "watch", level })}>
          {state ? "Restart" : "Start"}
        </button>

        {state && !state.over && (
          <button className="danger" onClick={game.stop}>
            Stop watching
          </button>
        )}

        {state?.storedGameId != null && (
          <a className="button" href={api.pgnUrl(state.storedGameId)} download>
            Download PGN
          </a>
        )}

        <SearchStats info={game.info.white ?? null} title="White" />
        <SearchStats info={game.info.black ?? null} title="Black" />
      </aside>

      <main className="board-column">
        {state ? (
          <>
            <div className="board-row">
              <EvalBar
                scoreCp={shown?.scoreCp ?? null}
                mate={shown?.mate ?? null}
                searchedBy={searchedBy}
              />
              <Board
                fen={state.fen}
                legal={[]}
                sideToMove={state.sideToMove}
                check={state.check}
                lastMove={state.moves.at(-1) ?? null}
              />
            </div>

            {state.over ? (
              <p className="result">
                <strong>{state.result}</strong> — {state.termination.replace(/-/g, " ")} after{" "}
                {state.moves.length} plies
              </p>
            ) : (
              <p className="muted">
                {state.sideToMove} to move · ply {state.moves.length + 1}
              </p>
            )}
            {game.error && <p className="error">{game.error}</p>}
          </>
        ) : (
          <div className="empty">
            <h2>Watch</h2>
            <p>Horizon against itself, both sides' searches on screen.</p>
          </div>
        )}
      </main>

      <aside className="panel">{state && <MoveList history={state.history} />}</aside>
    </div>
  );
}
