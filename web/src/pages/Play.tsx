// Play: a human against the hosted engine.

import { useEffect, useState } from "react";

import { api } from "../api/client";
import type { Color, EngineCatalogue } from "../api/types";
import { useGame } from "../api/useGame";
import { Board } from "../board/Board";
import { EvalBar } from "../components/EvalBar";
import { MoveList } from "../components/MoveList";
import { SearchStats } from "../components/SearchStats";

const TIME_CONTROLS = [
  { label: "untimed", initialMs: null, incrementMs: 0 },
  { label: "1+0", initialMs: 60_000, incrementMs: 0 },
  { label: "3+2", initialMs: 180_000, incrementMs: 2_000 },
  { label: "5+3", initialMs: 300_000, incrementMs: 3_000 },
  { label: "10+5", initialMs: 600_000, incrementMs: 5_000 },
];

function clockText(ms: number): string {
  const total = Math.max(0, Math.round(ms / 1000));
  return `${Math.floor(total / 60)}:${String(total % 60).padStart(2, "0")}`;
}

export function Play() {
  const game = useGame();
  const [colour, setColour] = useState<Color | "random">("white");
  const [level, setLevel] = useState(4);
  const [tc, setTc] = useState(0);
  const [catalogue, setCatalogue] = useState<EngineCatalogue | null>(null);

  useEffect(() => {
    api.engines().then(setCatalogue).catch(() => undefined);
  }, []);

  const state = game.state;
  const orientation: Color = state?.humanColor ?? (colour === "black" ? "black" : "white");

  // The engine's side, whether or not it is thinking right now. The panel
  // keeps showing the last completed search rather than blanking the moment
  // the move is played -- what the engine concluded is the interesting part,
  // and it is only on screen for as long as it took to find.
  const engineColour: Color = state?.humanColor === "white" ? "black" : "white";
  const shown = state ? (game.info[engineColour] ?? null) : null;
  const thinking = state?.engineToMove ? shown : null;

  const newGame = () =>
    game.start({
      mode: "play",
      color: colour,
      level,
      initialMs: TIME_CONTROLS[tc].initialMs,
      incrementMs: TIME_CONTROLS[tc].incrementMs,
    });

  return (
    <div className="page">
      <aside className="panel">
        <h2>New game</h2>

        <label>
          Colour
          <select value={colour} onChange={(e) => setColour(e.target.value as Color | "random")}>
            <option value="white">White</option>
            <option value="black">Black</option>
            <option value="random">Random</option>
          </select>
        </label>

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

        <label>
          Time control
          <select value={tc} onChange={(e) => setTc(Number(e.target.value))}>
            {TIME_CONTROLS.map((row, index) => (
              <option key={row.label} value={index}>
                {row.label}
              </option>
            ))}
          </select>
        </label>

        <button className="primary" onClick={newGame}>
          {state ? "Restart" : "Start"}
        </button>

        {state && !state.over && (
          <button onClick={game.resign} className="danger">
            Resign
          </button>
        )}

        {state?.storedGameId != null && (
          <a className="button" href={api.pgnUrl(state.storedGameId)} download>
            Download PGN
          </a>
        )}

        <p className="muted small">
          Level is a node cap: the engine thinks less rather than playing a move it knows is worse.
        </p>
      </aside>

      <main className="board-column">
        {state ? (
          <>
            <div className="board-row">
              {/* The score is signed from the point of view of whoever
                  searched, which is the engine -- not of whoever is to move
                  now. Passing the current side to move would flip the bar on
                  every move the engine makes. */}
              <EvalBar
                scoreCp={shown?.scoreCp ?? null}
                mate={shown?.mate ?? null}
                searchedBy={engineColour}
              />
              <div>
                <PlayerBar
                  name={orientation === "white" ? state.black : state.white}
                  ms={
                    state.clock
                      ? orientation === "white"
                        ? state.clock.blackMs
                        : state.clock.whiteMs
                      : null
                  }
                  toMove={state.sideToMove !== orientation}
                />
                <Board
                  fen={state.fen}
                  legal={state.engineToMove ? [] : state.legal}
                  orientation={orientation}
                  sideToMove={state.sideToMove}
                  check={state.check}
                  lastMove={state.moves.at(-1) ?? null}
                  onMove={state.over || state.engineToMove ? undefined : game.play}
                />
                <PlayerBar
                  name={orientation === "white" ? state.white : state.black}
                  ms={
                    state.clock
                      ? orientation === "white"
                        ? state.clock.whiteMs
                        : state.clock.blackMs
                      : null
                  }
                  toMove={state.sideToMove === orientation}
                />
              </div>
            </div>

            {state.over && (
              <p className="result">
                <strong>{state.result}</strong> — {state.termination.replace(/-/g, " ")}
              </p>
            )}
            {game.error && <p className="error">{game.error}</p>}
          </>
        ) : (
          <div className="empty">
            <h2>Horizon</h2>
            <p>Pick a colour and a level, then press Start.</p>
          </div>
        )}
      </main>

      <aside className="panel">
        <SearchStats
          info={shown}
          title={`${state?.engineName ?? "Engine"}${thinking ? " · thinking" : ""}`}
        />
        {state && <MoveList history={state.history} />}
      </aside>
    </div>
  );
}

function PlayerBar({ name, ms, toMove }: { name: string; ms: number | null; toMove: boolean }) {
  return (
    <div className={`playerbar${toMove ? " active" : ""}`}>
      <span>{name}</span>
      {ms !== null && <span className="clock">{clockText(ms)}</span>}
    </div>
  );
}
