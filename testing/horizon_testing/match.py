"""Paired-opening games between two UCI engines.

Each opening is played twice with colours reversed. That cancels opening bias
and, more importantly, makes the *pair* the unit of observation: a pair scores
0, 1/2, 1, 3/2 or 2 points, and the pentanomial distribution over those five
outcomes has materially less variance than treating the two games as
independent. See `sprt.py`.

A third engine process acts as referee. It supplies the legal moves after
every ply and the terminal state of every position. Nothing here decides a
chess question for itself -- which is what makes "no illegal moves in N games"
a result this runner measures rather than assumes, and what let it catch an
engine playing into a check it had not been told about.
"""

from __future__ import annotations

import time
from collections import Counter
from dataclasses import dataclass, field

from .engine import Engine, EngineDied, ProtocolError
from .sprt import EloInterval, Pentanomial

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
class Ply:
    """One move as it was played: what the mover saw, and what it chose."""

    move: str
    fen: str  # the position the move was played from, as the referee sees it
    score: int | None  # centipawns, from the mover's point of view
    mate: int | None
    depth: int
    ms: int | None = None  # time the mover took, as the harness measured it


def parse_clock(go: str) -> tuple[int, int] | None:
    """(base, increment) in milliseconds for a `clock BASE+INC` go string.

    A clock travels as a go string, like `go nodes N`, so that everything
    that stores or passes a go string (the pool, the queue, the game log)
    carries it unchanged. `play_game` turns it into `go wtime .. btime ..
    winc .. binc ..` for each move. Any other string is sent as it is.
    """
    if not go.startswith("clock "):
        return None
    base, _, inc = go.split()[1].partition("+")
    return int(base), int(inc or 0)


@dataclass
class GameRecord:
    """A finished game, kept so it can be replayed and looked at later.

    Recording costs nothing extra: the score and depth come from the `info`
    lines the driver reads anyway, and the FEN from the status call the
    referee makes every ply to decide whether the game is over.
    """

    white: str  # "A" or "B"
    black: str
    opening: list[str]
    plies: list[Ply] = field(default_factory=list)
    result: str = "*"
    reason: str = ""
    final_fen: str = ""


@dataclass(frozen=True)
class Adjudication:
    """When a game may be ended early, by both engines' own scores (D44).

    Opt-in, and recorded wherever it is used: an adjudicated match is not
    the same experiment as one played out. Each rule needs *both* engines to
    agree, each from its own side, so one engine's misjudgement cannot end a
    game it would have lost.

    - Resign: each engine's last `resign_moves` scores say the same side is
      ahead by at least `resign_cp`. A mate score counts as decisive.
    - Draw: after move `draw_after`, each engine's last `draw_moves` scores
      are within `draw_cp` of zero. A mate score never is.

    A move with no score (no `info` line) breaks both streaks.
    """

    resign_cp: int = 1000
    resign_moves: int = 5
    draw_cp: int = 10
    draw_moves: int = 8
    draw_after: int = 40

    def verdict(self, plies: list[Ply], moves_played: int) -> tuple[str, str] | None:
        """(result, reason) if the game should end now, else None.

        `plies` are the game's moves after the opening, in order;
        `moves_played` is the whole game's length in plies, opening included.
        """
        white = [_white_view(p) for p in plies if p.fen.split()[1] == "w"]
        black = [_white_view(p) for p in plies if p.fen.split()[1] == "b"]

        n = self.resign_moves
        if len(white) >= n and len(black) >= n:
            last = white[-n:] + black[-n:]
            if all(s is not None and s >= self.resign_cp for s in last):
                return "1-0", "adjudicated resign"
            if all(s is not None and s <= -self.resign_cp for s in last):
                return "0-1", "adjudicated resign"

        n = self.draw_moves
        if moves_played >= 2 * self.draw_after and len(white) >= n and len(black) >= n:
            last = white[-n:] + black[-n:]
            if all(s is not None and abs(s) <= self.draw_cp for s in last):
                return "1/2-1/2", "adjudicated draw"

        return None


def _white_view(ply: Ply) -> float | None:
    """The mover's score from White's side; a mate is infinitely large."""
    if ply.mate is not None:
        score = float("inf") if ply.mate > 0 else float("-inf")
    elif ply.score is not None:
        score = float(ply.score)
    else:
        return None
    return score if ply.fen.split()[1] == "w" else -score


@dataclass
class PairResult:
    """One opening played twice, scored from A's point of view.

    `points` is A's total over the two games and is what feeds the
    pentanomial. A pair where either game failed is not scored at all --
    half a pair is not an observation, and quietly counting it as a draw
    would bias the result towards whichever engine did not crash.
    """

    points: float = 0.0
    games: int = 0
    endings: Counter = field(default_factory=Counter)
    failures: list[str] = field(default_factory=list)
    illegal: int = 0
    crashes: int = 0
    records: list[GameRecord] = field(default_factory=list)

    @property
    def complete(self) -> bool:
        return self.games == 2 and not self.failures


def play_game(
    white: Engine,
    black: Engine,
    opening: list[str],
    referee: Engine,
    go: str,
    record: GameRecord | None = None,
    adjudication: Adjudication | None = None,
):
    """Returns (result, reason) where result is '1-0', '0-1' or '1/2-1/2'.

    When `record` is given, every move played is appended to it, and the
    result, reason and final position are filled in when the game ends.
    `adjudication` lets the engines' scores end the game early; the rules
    are consulted first, so a mate on the board is still a checkmate.

    With a clock (`parse_clock`), each side is charged the time from `go`
    to `bestmove` and gets the increment after its move. A side whose time
    runs out loses ("time forfeit"), and the move it was late with is not
    played. Not modelled: a flag against a lone king is a draw under FIDE
    rules; here it is a loss, which only matters if it ever happens.
    """
    for engine in (white, black):
        engine.new_game()

    moves = list(opening)
    if record is None:
        record = GameRecord(white="", black="", opening=list(opening))

    def finish(result: str, reason: str, fen: str):
        record.result, record.reason, record.final_fen = result, reason, fen
        return result, reason

    clock = parse_clock(go)
    remaining = {"white": clock[0], "black": clock[0]} if clock else {}

    for _ in range(MAX_PLIES):
        status = referee.status(moves)

        if status.result == "checkmate":
            # The side to move has no moves and is in check, so it lost.
            return finish(("0-1" if status.side_to_move == "white" else "1-0"), "checkmate",
                          status.fen)
        if status.over:
            return finish("1/2-1/2", status.result, status.fen)
        if adjudication is not None:
            verdict = adjudication.verdict(record.plies, len(moves))
            if verdict:
                return finish(*verdict, status.fen)

        side = status.side_to_move
        engine = white if side == "white" else black
        command = go
        if clock:
            command = (f"go wtime {remaining['white']} btime {remaining['black']}"
                       f" winc {clock[1]} binc {clock[1]}")
        analysis = engine.analyse(moves, command)
        move = analysis.best

        if clock:
            remaining[side] -= analysis.ms
            if remaining[side] < 0:
                return finish("0-1" if side == "white" else "1-0", "time forfeit", status.fen)
            remaining[side] += clock[1]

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
        record.plies.append(Ply(move, status.fen, analysis.score, analysis.mate, analysis.depth,
                                analysis.ms))

    return finish("1/2-1/2", "move limit", referee.status(moves).fen)


def play_pair(
    a: Engine,
    b: Engine,
    opening: list[str],
    referee: Engine,
    go: str,
    adjudication: Adjudication | None = None,
) -> PairResult:
    """Play one opening twice, A with white then A with black."""
    pair = PairResult()

    for swapped in (False, True):
        white, black = (b, a) if swapped else (a, b)
        record = GameRecord(white="B" if swapped else "A", black="A" if swapped else "B",
                            opening=list(opening))

        try:
            outcome, reason = play_game(white, black, opening, referee, go, record, adjudication)
        except (IllegalMove, ProtocolError) as e:
            pair.failures.append(str(e))
            pair.illegal += 1
            continue
        except EngineDied as e:
            # A crash is a finding, not a harness failure. Record it and let
            # it propagate: every later game would use a dead process.
            pair.failures.append(str(e))
            pair.crashes += 1
            raise

        pair.games += 1
        pair.endings[reason] += 1
        pair.records.append(record)

        if outcome == "1/2-1/2":
            pair.points += 0.5
        elif (outcome == "1-0") != swapped:
            pair.points += 1.0

    return pair


@dataclass
class MatchResult:
    penta: Pentanomial = field(default_factory=Pentanomial)
    wins: int = 0  # A's games, in scored pairs
    draws: int = 0
    losses: int = 0
    illegal: int = 0
    crashes: int = 0
    discarded: int = 0
    endings: Counter = field(default_factory=Counter)
    seconds: float = 0.0

    @property
    def pairs(self) -> int:
        return self.penta.pairs

    @property
    def games(self) -> int:
        return self.penta.games

    @property
    def elo(self) -> EloInterval | None:
        return self.penta.elo()

    @property
    def clean(self) -> bool:
        """No illegal move, no crash. False is a bug in an engine, always."""
        return self.illegal == 0 and self.crashes == 0

    def add(self, pair: PairResult) -> None:
        self.illegal += pair.illegal
        self.crashes += pair.crashes
        self.endings.update(pair.endings)

        if pair.complete:
            self.penta.add(pair.points)
            for record in pair.records:
                if record.result == "1/2-1/2":
                    self.draws += 1
                elif (record.result == "1-0") == (record.white == "A"):
                    self.wins += 1
                else:
                    self.losses += 1
        else:
            self.discarded += 1

    def merge(self, other: "MatchResult") -> None:
        self.penta.merge(other.penta)
        self.wins += other.wins
        self.draws += other.draws
        self.losses += other.losses
        self.illegal += other.illegal
        self.crashes += other.crashes
        self.discarded += other.discarded
        self.endings.update(other.endings)
        self.seconds = max(self.seconds, other.seconds)

    def summary(self, a: str = "A", b: str = "B") -> str:
        # Games as played. Before G14 this line was the pentanomial's lossy
        # recovery, which reads every win-and-loss pair as two draws.
        wins, losses, draws = self.wins, self.losses, self.draws
        lines = [
            f"{self.games} games ({self.pairs} pairs) in {self.seconds:.0f}s",
            f"{a} +{wins} ={draws} -{losses}"
            + (f"   {100 * self.penta.score:.1f}%" if self.games else ""),
            f"pentanomial: {self.penta}",
            f"endings: {dict(self.endings)}",
            f"illegal moves: {self.illegal}   crashes: {self.crashes}"
            + (f"   discarded pairs: {self.discarded}" if self.discarded else ""),
        ]
        if self.elo:
            lines.append(f"Elo({a} - {b}) = {self.elo}")
        return "\n".join(lines)


def play_match(
    engine_a: str,
    engine_b: str,
    openings: list[list[str]],
    go: str = "go nodes 20000",
    referee_path: str | None = None,
    options_a: dict[str, str] | None = None,
    options_b: dict[str, str] | None = None,
    on_pair=None,
) -> MatchResult:
    """Play every opening in `openings` as a pair, in this process.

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

    For anything long enough to care about, use `pool.run_pairs`: this runs
    one game at a time on one core.
    """
    referee = Engine(referee_path or engine_a, name="referee")
    a = Engine(engine_a, name="A", options=options_a)
    b = Engine(engine_b, name="B", options=options_b)

    result = MatchResult()
    started = time.time()

    try:
        for index, opening in enumerate(openings):
            pair = play_pair(a, b, opening, referee, go)
            for failure in pair.failures:
                print(failure)
            result.add(pair)

            result.seconds = time.time() - started
            if on_pair:
                on_pair(index + 1, len(openings), result)
    finally:
        result.seconds = time.time() - started
        for engine in (a, b, referee):
            engine.quit()

    return result
