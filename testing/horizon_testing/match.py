"""Paired-opening match between two UCI engines.

Each opening is played twice with colours reversed. That cancels opening bias
and roughly halves the games needed for the same confidence, which is the
single cheapest statistical improvement available.

A third engine process acts as referee. It supplies the legal moves after
every ply and the terminal state of every position, and it generates the
openings. Nothing here decides a chess question for itself -- which is what
makes "no illegal moves in N games" a result this runner measures rather than
assumes, and what let it catch an engine playing into a check it had not been
told about.
"""

from __future__ import annotations

import random
import time
from collections import Counter
from dataclasses import dataclass, field

from .elo import Elo, elo_with_interval
from .engine import Engine, EngineDied, ProtocolError

MAX_PLIES = 400


class IllegalMove(RuntimeError):
    def __init__(
        self,
        engine: Engine,
        move: str,
        fen: str,
        legal: list[str],
        moves: list[str],
        engine_fen: str = "",
    ) -> None:
        # The move list is the important part: it is what makes the failure
        # replayable against the engine by hand. The engine's own view of the
        # position is the second most important, because a mismatch there says
        # the problem is bookkeeping rather than search.
        mismatch = ""
        if engine_fen and engine_fen != fen:
            mismatch = f"\n  ENGINE DISAGREES ABOUT THE POSITION:\n  engine:   {engine_fen}"

        super().__init__(
            f"{engine.name} ({engine.path}) played {move}, which is not legal\n"
            f"  position: {fen}\n"
            f"  legal:    {' '.join(legal)}"
            f"{mismatch}\n"
            f"  moves:    {' '.join(moves)}\n"
            f"  transcript:\n{engine.transcript()}"
        )
        self.engine = engine
        self.move = move
        self.fen = fen
        self.moves = list(moves)


@dataclass
class MatchResult:
    wins: int = 0
    losses: int = 0
    draws: int = 0
    illegal: int = 0
    crashes: int = 0
    endings: Counter = field(default_factory=Counter)
    seconds: float = 0.0

    @property
    def games(self) -> int:
        return self.wins + self.losses + self.draws

    @property
    def elo(self) -> Elo | None:
        return elo_with_interval(self.wins, self.losses, self.draws)

    def summary(self, a: str = "A", b: str = "B") -> str:
        lines = [
            f"{self.games} games in {self.seconds:.0f}s",
            f"{a} +{self.wins} ={self.draws} -{self.losses}"
            + (f"   {100 * (self.wins + 0.5 * self.draws) / self.games:.1f}%" if self.games else ""),
            f"endings: {dict(self.endings)}",
            f"illegal moves: {self.illegal}   crashes: {self.crashes}",
        ]
        if self.elo:
            lines.append(f"Elo({a} - {b}) = {self.elo}")
        return "\n".join(lines)


def make_openings(referee: Engine, count: int, plies: int = 6, seed: int = 0) -> list[list[str]]:
    """Random legal opening sequences, walked by the referee.

    Random rather than a curated book, because a balanced book is its own
    project and randomness is unbiased between two engines. M6 wants real
    books; the interface will not change.
    """
    rng = random.Random(seed)
    books: list[list[str]] = []
    seen: set[tuple[str, ...]] = set()

    while len(books) < count:
        moves: list[str] = []
        for _ in range(plies):
            legal = referee.legal_moves(moves)
            if not legal:
                break
            moves.append(rng.choice(legal))
        else:
            key = tuple(moves)
            if key not in seen:
                seen.add(key)
                books.append(moves)

    return books


def play_game(white: Engine, black: Engine, opening: list[str], referee: Engine, go: str):
    """Returns (result, reason) where result is '1-0', '0-1' or '1/2-1/2'."""
    for engine in (white, black):
        engine.new_game()

    moves = list(opening)

    for _ in range(MAX_PLIES):
        status = referee.status(moves)

        if status.result == "checkmate":
            # The side to move has no moves and is in check, so it lost.
            return ("0-1" if status.side_to_move == "white" else "1-0"), "checkmate"
        if status.over:
            return "1/2-1/2", status.result

        engine = white if status.side_to_move == "white" else black
        move = engine.best_move(moves, go)

        legal = referee.legal_moves(moves)
        if move not in legal:
            # Ask the offending engine what position *it* thinks it is on.
            # An engine that returns a move legal somewhere else has usually
            # not miscalculated -- it has lost track of the position, and the
            # two FENs say so immediately.
            try:
                own = engine.status(moves).fen
            except Exception:
                own = "(could not be read)"

            raise IllegalMove(engine, move, status.fen, legal, moves, own)

        moves.append(move)

    return "1/2-1/2", "move limit"


def play_match(
    engine_a: str,
    engine_b: str,
    pairs: int,
    go: str = "go nodes 20000",
    seed: int = 0,
    opening_plies: int = 6,
    referee_path: str | None = None,
    options_a: dict[str, str] | None = None,
    options_b: dict[str, str] | None = None,
    on_progress=None,
) -> MatchResult:
    """`pairs` openings, each played twice with colours reversed.

    `go` is passed to both engines verbatim, so the caller chooses equal nodes
    (reproducible, for per-patch A/Bs) or equal wall clock (the headline
    metric, and what the rest of the world measures).

    `referee_path` defaults to engine A. Name it explicitly when testing older
    binaries: the referee decides when games end, so it should be the build
    whose rules you trust, not whichever engine happens to be player A.

    `options_a` and `options_b` are UCI options applied at startup. With a
    HORIZON_TUNE build these make it possible to measure one heuristic against
    itself -- same binary, same commit, one option changed -- which is a far
    cleaner experiment than building two engines and hoping nothing else
    differed.
    """
    referee = Engine(referee_path or engine_a, name="referee")
    a = Engine(engine_a, name="A", options=options_a)
    b = Engine(engine_b, name="B", options=options_b)

    result = MatchResult()
    started = time.time()

    try:
        openings = make_openings(referee, pairs, opening_plies, seed)

        for index, opening in enumerate(openings):
            for swapped in (False, True):
                white, black = (b, a) if swapped else (a, b)

                try:
                    outcome, reason = play_game(white, black, opening, referee, go)
                except IllegalMove as e:
                    print(e)
                    result.illegal += 1
                    continue
                except ProtocolError as e:
                    print(e)
                    result.illegal += 1
                    continue
                except EngineDied as e:
                    # A crash is a finding, not a harness failure. Report it
                    # loudly and stop: every later game would use a dead
                    # process.
                    print(e)
                    result.crashes += 1
                    raise

                result.endings[reason] += 1

                if outcome == "1/2-1/2":
                    result.draws += 1
                elif (outcome == "1-0") != swapped:
                    result.wins += 1
                else:
                    result.losses += 1

            result.seconds = time.time() - started
            if on_progress:
                on_progress(index + 1, len(openings), result)
    finally:
        result.seconds = time.time() - started
        for engine in (a, b, referee):
            engine.quit()

    return result
