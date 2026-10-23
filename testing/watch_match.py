#!/usr/bin/env python3
"""Watch a match as it is played: a board, an eval bar and a scoreboard.

    testing/watch_match.py data/g6/nodes.jsonl [--speed 6] [--plain]

Follows the file `run_match.py --games` (or `run_sprt.py --games`) writes and replays its games in the
terminal, move by move, while the match runs. It reads the file and nothing
else, so it costs the match nothing and can be started, stopped and started
again at any point; it always begins from the first game in the file.

It also follows the sample of games `horizon datagen --sample-games` writes:
one game in N of a self-play run, in the same format, scored as White
against Black, since both sides are the same net.

Games reach the file when their pair finishes, so the board is a replay of
a game that has just ended, not one still in progress. Decisive games are
replayed first. The engines' own scores drive the eval bar, from White's
point of view, and come from whichever side was to move: the two engines
disagreeing about a position is part of what there is to watch.

`--plain` prints one line per game instead, for a log or a terminal without
ANSI support. Needs Python 3.10+ and no packages; it runs on Windows too.
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing.sprt import Pentanomial, Sprt  # noqa: E402

GLYPHS = {"k": "♚", "q": "♛", "r": "♜", "b": "♝", "n": "♞", "p": "♟"}
MATE_CP = 10_000
SPARK = "▁▂▃▄▅▆▇█"

RESET = "\x1b[0m"
BOLD = "\x1b[1m"
DIM = "\x1b[2m"
GREEN = "\x1b[32m"
RED = "\x1b[31m"
YELLOW = "\x1b[33m"
CYAN = "\x1b[36m"
LIGHT_SQ = "\x1b[48;5;180m"
DARK_SQ = "\x1b[48;5;94m"
LAST_SQ = "\x1b[48;5;143m"
WHITE_PC = "\x1b[38;5;231m"
BLACK_PC = "\x1b[38;5;16m"


# -- reading the file ---------------------------------------------------------
@dataclass
class Game:
    number: int
    pair: int
    white: str
    black: str
    opening: list[str]
    moves: list[str]
    fens: list[str]
    evals: list[int]  # centipawns, White's point of view, after each search
    depths: list[int]
    result: str
    reason: str
    final_fen: str

    @classmethod
    def from_line(cls, row: dict) -> "Game":
        evals = []
        for fen, score, mate in zip(row["fens"], row["scores"], row["mates"]):
            if mate is not None:
                cp = MATE_CP if mate > 0 else -MATE_CP
            else:
                cp = score or 0
            evals.append(cp if fen.split()[1] == "w" else -cp)
        return cls(
            # datagen numbers its games itself: one in N is sampled.
            number=row.get("number", row["pair"] * 2 + row["game"] + 1),
            pair=row["pair"],
            white=row["white"],
            black=row["black"],
            opening=row["opening"],
            moves=row["moves"],
            fens=row["fens"],
            evals=evals,
            depths=row["depths"],
            result=row["result"],
            reason=row["reason"],
            final_fen=row["final_fen"],
        )

    @property
    def winner(self) -> str | None:
        return {"1-0": self.white, "0-1": self.black}.get(self.result)

    @property
    def full_moves(self) -> int:
        return (len(self.opening) + len(self.moves) + 1) // 2

    def comeback(self) -> int:
        """How far behind the eventual winner thought it was, in centipawns,
        by its own scores only: the loser misjudging a position is not a
        comeback. Zero for a draw or a win from the front."""
        if not self.winner:
            return 0
        # By the result, not the name: in self-play both sides have the same one.
        side, sign = ("w", 1) if self.result == "1-0" else ("b", -1)
        own = (sign * e for e, fen in zip(self.evals, self.fens) if fen.split()[1] == side)
        return max(0, -min(own, default=0))


class Follower:
    """Reads complete lines from a file that is still being written."""

    def __init__(self, path: Path) -> None:
        self.path = path
        self._f = None
        self._partial = ""

    def poll(self) -> list[dict]:
        if self._f is None:
            if not self.path.exists():
                return []
            self._f = self.path.open("r", encoding="utf-8")
        rows = []
        while True:
            chunk = self._f.readline()
            if not chunk:
                return rows
            self._partial += chunk
            if not self._partial.endswith("\n"):
                return rows  # the writer is mid-line; finish it next poll
            line, self._partial = self._partial, ""
            if line.strip():
                rows.append(json.loads(line))


# -- the match so far ----------------------------------------------------------
@dataclass
class Match:
    a: str = "A"
    b: str = "B"
    go: str = ""
    pairs: int = 0
    self_play: bool = False  # datagen's sample: wins/losses are White's/Black's
    sprt: Sprt | None = None  # run_sprt.py's bounds, for the live LLR
    started: float = 0.0
    ended: float | None = None
    summary: str = ""
    games: list[Game] = field(default_factory=list)
    penta: Pentanomial = field(default_factory=Pentanomial)
    wins: int = 0
    losses: int = 0
    draws: int = 0
    endings: dict[str, int] = field(default_factory=dict)
    _open_pairs: dict[int, list[Game]] = field(default_factory=dict)

    def add(self, row: dict) -> Game | None:
        kind = row.get("type")
        if kind == "match":
            self.a, self.b, self.go = row["a"], row["b"], row["go"]
            self.pairs, self.started = row["pairs"], row["started"]
            self.self_play = row.get("source") == "datagen" or self.a == self.b
            self.sprt = Sprt(**row["sprt"]) if row.get("sprt") else None
            # A restarted datagen run appends a new header after the old end.
            self.ended, self.summary = None, ""
            return None
        if kind == "end":
            self.ended, self.summary = row["time"], row["summary"]
            return None

        game = Game.from_line(row)
        self.games.append(game)
        self.endings[game.reason] = self.endings.get(game.reason, 0) + 1
        if self.self_play:
            self.wins += game.result == "1-0"
            self.losses += game.result == "0-1"
            self.draws += game.result not in ("1-0", "0-1")
            return game
        if game.winner == self.a:
            self.wins += 1
        elif game.winner == self.b:
            self.losses += 1
        else:
            self.draws += 1

        # The Elo comes from whole pairs, as the match runner scores it.
        halves = self._open_pairs.setdefault(game.pair, [])
        halves.append(game)
        if len(halves) == 2:
            points = sum(1.0 if g.winner == self.a else 0.5 if not g.winner else 0.0
                         for g in halves)
            self.penta.add(points)
            del self._open_pairs[game.pair]
        return game

    @property
    def total(self) -> int:
        return 2 * self.pairs

    def elapsed(self) -> float:
        if not self.started:
            return 0.0
        return (self.ended or time.time()) - self.started


# -- drawing -------------------------------------------------------------------
def fen_board(fen: str) -> list[list[str]]:
    """The piece placement field as an 8x8 grid, rank 8 first. Display only:
    the engine is the rules authority and has already ruled on every move."""
    rows = []
    for rank in fen.split()[0].split("/"):
        row: list[str] = []
        for ch in rank:
            row.extend(["."] * int(ch) if ch.isdigit() else [ch])
        rows.append(row)
    return rows


def square_index(square: str) -> tuple[int, int]:
    return 8 - int(square[1]), ord(square[0]) - ord("a")


def describe(move: str, fen: str) -> str:
    """Long algebraic for the eye: Ng1-f3, e5xd6, e7-e8=Q."""
    board = fen_board(fen)
    r, c = square_index(move[:2])
    tr, tc = square_index(move[2:4])
    piece = board[r][c].upper()
    if piece == "K" and abs(tc - c) == 2:
        return "O-O" if tc > c else "O-O-O"
    sep = "x" if board[tr][tc] != "." else "-"
    promo = f"={move[4].upper()}" if len(move) > 4 else ""
    return f"{'' if piece == 'P' else piece}{move[:2]}{sep}{move[2:4]}{promo}"


def draw_board(fen: str, last: str | None) -> list[str]:
    board = fen_board(fen)
    marked = {square_index(last[:2]), square_index(last[2:4])} if last else set()
    lines = []
    for r, row in enumerate(board):
        cells = []
        for c, piece in enumerate(row):
            bg = LAST_SQ if (r, c) in marked else LIGHT_SQ if (r + c) % 2 == 0 else DARK_SQ
            if piece == ".":
                cells.append(f"{bg}   ")
            else:
                fg = WHITE_PC if piece.isupper() else BLACK_PC
                cells.append(f"{bg}{fg} {GLYPHS[piece.lower()]} ")
        lines.append(f" {DIM}{8 - r}{RESET} " + "".join(cells) + RESET)
    lines.append("    " + "".join(f" {f} " for f in "abcdefgh"))
    return lines


def eval_text(cp: int) -> str:
    if abs(cp) >= MATE_CP:
        return "#" if cp > 0 else "-#"
    return f"{cp / 100:+.2f}"


def eval_bar(cp: int, height: int = 8) -> list[str]:
    """A vertical bar, White's share from the bottom, saturating at ±6."""
    share = 0.5 + max(-600, min(600, cp)) / 1200
    filled = round(share * height * 2)  # half-cells
    cells = []
    for row in range(height):
        from_bottom = height - 1 - row
        level = filled - 2 * from_bottom
        cells.append("██" if level >= 2 else "▄▄" if level == 1 else "  ")
    return [f"\x1b[38;5;255m\x1b[48;5;238m{c}{RESET}" for c in cells]


def sparkline(evals: list[int], width: int, cursor: int | None = None) -> str:
    if not evals:
        return ""
    step = max(1, -(-len(evals) // width))
    out = []
    for i in range(0, len(evals), step):
        cp = max(-600, min(600, evals[i]))
        ch = SPARK[min(7, int((cp + 600) / 1200 * 8))]
        if cursor is not None and i <= cursor < i + step:
            ch = f"{YELLOW}{ch}{RESET}"
        out.append(ch)
    return "".join(out)


def colour_for(game: Game, hero: str) -> str:
    return GREEN if game.winner == hero else RED if game.winner else DIM


def headline(game: Game, hero: str) -> str:
    if game.white == game.black:
        text = {"1-0": "White won", "0-1": "Black won"}.get(game.result, "Drawn")
    elif game.winner:
        loser = game.black if game.winner == game.white else game.white
        side = "White" if game.winner == game.white else "Black"
        text = f"{game.winner} beat {loser} as {side}"
    else:
        text = f"{game.white} and {game.black} drew"
    return f"#{game.number:<4} {text}, {game.reason}, {game.full_moves} moves"


def storylines(match: Match) -> list[str]:
    decisive = [g for g in match.games if g.winner]
    lines = []
    if decisive:
        quick = min(decisive, key=lambda g: g.full_moves)
        lines.append(f"Quickest win:     #{quick.number} {quick.winner} in {quick.full_moves} moves"
                     f" ({quick.reason})")
        comeback = max(decisive, key=Game.comeback)
        if comeback.comeback() >= 150:
            lines.append(f"Biggest comeback: #{comeback.number} {comeback.winner} was "
                         f"{eval_text(-comeback.comeback())} down and won")
    if match.games:
        longest = max(match.games, key=lambda g: g.full_moves)
        lines.append(f"Longest game:     #{longest.number} {longest.full_moves} moves, "
                     f"{longest.result} ({longest.reason})")
    return lines


def score_line(match: Match) -> str:
    played = match.wins + match.losses + match.draws
    pct = 100 * (match.wins + 0.5 * match.draws) / played if played else 50.0
    if match.self_play:
        return (f"{BOLD}{match.a}{RESET} self-play   White {GREEN}+{match.wins}{RESET} "
                f"={match.draws} Black {RED}+{match.losses}{RESET}   White scores {pct:.1f}%")
    elo = match.penta.elo()
    elo_text = f"Elo {elo.estimate:+.0f} ± {elo.margin:.0f}" if elo else "Elo —"
    llr = ""
    if match.sprt:
        status = match.sprt.status(match.penta)
        llr = f"   LLR {status.llr:+.2f} [{status.lower:.2f}, {status.upper:.2f}]"
    return (f"{BOLD}{match.a}{RESET}  {GREEN}+{match.wins}{RESET} ={match.draws} "
            f"{RED}-{match.losses}{RESET}   {pct:.1f}%   {BOLD}{elo_text}{RESET}"
            f"   vs {match.b}{llr}")


def progress_bar(done: int, total: int, width: int) -> str:
    if not total:
        return ""
    filled = round(width * done / total)
    return f"{CYAN}{'█' * filled}{DIM}{'░' * (width - filled)}{RESET} {done}/{total}"


def clock(seconds: float) -> str:
    m, s = divmod(int(seconds), 60)
    h, m = divmod(m, 60)
    return f"{h}h{m:02d}m{s:02d}s" if h else f"{m}m{s:02d}s"


# -- the replay ----------------------------------------------------------------
class Replay:
    """Which game is on the board, and how far into it."""

    def __init__(self) -> None:
        self.game: Game | None = None
        self.ply = 0
        self.hold = 0  # frames to linger on the final position
        self.shown: set[int] = set()

    def next_game(self, match: Match) -> None:
        fresh = [g for g in match.games if g.number not in self.shown]
        if fresh:
            # Newest decisive game first; draws when nothing else is waiting.
            decisive = [g for g in fresh if g.winner]
            self.game = (decisive or fresh)[-1]
        elif match.games:
            # Everything has been shown: cycle the storyline games.
            picks = [g for g in match.games if g.winner] or match.games
            self.game = max(picks, key=lambda g: (g.comeback(), -g.full_moves))
            self.shown.clear()
        else:
            self.game = None
            return
        self.shown.add(self.game.number)
        self.ply = 0
        self.hold = 0

    def step(self, match: Match, linger: int) -> None:
        if self.game is None:
            self.next_game(match)
            return
        if self.ply < len(self.game.moves):
            self.ply += 1
        elif self.hold < linger:
            self.hold += 1
        else:
            self.next_game(match)


def render(match: Match, replay: Replay, recent: list[Game]) -> str:
    width = min(shutil.get_terminal_size((100, 40)).columns, 110)
    out = []
    title = f" HORIZON  ·  {match.a} vs {match.b}  ·  {match.go}"
    status = "finished" if match.ended else "live"
    out.append(f"{BOLD}{title}{RESET}   {DIM}{status} · {clock(match.elapsed())}{RESET}")
    out.append(DIM + "─" * (width - 1) + RESET)

    game = replay.game
    if game is None:
        out.append("")
        out.append("  Waiting for the first game to finish…")
    else:
        hero = match.a
        ply = replay.ply
        fen = game.fens[ply] if ply < len(game.fens) else game.final_fen
        last = game.moves[ply - 1] if ply else (game.opening[-1] if game.opening else None)
        cp = game.evals[min(ply, len(game.evals) - 1)] if game.evals else 0
        board = draw_board(fen, last)
        bar = eval_bar(cp)

        mover = game.white if fen.split()[1] == "w" else game.black
        info = [
            f"{BOLD}Game #{game.number}{RESET}"
            + ("  (sampled)" if match.self_play else f"  (pair {game.pair + 1})"),
            f"♔ {game.white}   ♚ {game.black}",
            "",
            f"Book: {' '.join(game.opening)}",
            "",
        ]
        if ply < len(game.moves):
            move_no = (len(game.opening) + ply) // 2 + 1
            dots = "." if (len(game.opening) + ply) % 2 == 0 else "…"
            depth = game.depths[ply]
            info.append(f"{move_no}{dots} {BOLD}{describe(game.moves[ply], fen)}{RESET}"
                        f"   {mover}: {eval_text(game.evals[ply])} at depth {depth}")
        else:
            info.append(f"{colour_for(game, hero)}{BOLD}{game.result}  {game.reason}{RESET}")
        info.append("")
        info.append(f"Eval  {sparkline(game.evals, 44, ply)}")
        info.append(f"      {DIM}White's view, whole game; yellow = now{RESET}")

        out.append("")
        for i, row in enumerate(board):
            side = bar[i] if i < len(bar) else "  "
            text = info[i] if i < len(info) else ""
            out.append(f"{row} {side}  {text}")
        out.append(f"{'':28}{eval_text(cp):>6}")

    out.append(DIM + "─" * (width - 1) + RESET)
    played = len(match.games)
    out.append(" " + score_line(match))
    out.append(" " + progress_bar(played, match.total, 40) +
               (f"   ~{clock(match.elapsed() / played * (match.total - played))} to go"
                if played and match.total and not match.ended else ""))
    ends = "  ·  ".join(f"{k} {v}" for k, v in sorted(match.endings.items(), key=lambda x: -x[1]))
    out.append(f" {DIM}{ends}{RESET}")
    out.append("")
    out.append(f" {BOLD}Latest results{RESET}")
    for g in recent[-6:][::-1]:
        out.append(f"   {colour_for(g, match.a)}{headline(g, match.a)}{RESET}")
    stories = storylines(match)
    if stories:
        out.append("")
        out.append(f" {BOLD}Storylines{RESET}")
        out.extend(f"   {line}" for line in stories)
    if match.ended:
        out.append("")
        out.append(f" {YELLOW}Match over.{RESET} Still replaying; Ctrl+C to leave.")
    return "\x1b[H" + "\n".join(line + "\x1b[K" for line in out) + "\x1b[J"


def plain(match: Match, game: Game) -> str:
    total = match.total or "?"
    tally = (f"White +{match.wins} ={match.draws} Black +{match.losses}" if match.self_play
             else f"{match.a} +{match.wins} ={match.draws} -{match.losses}")
    return f"{len(match.games):5d}/{total}  {headline(game, match.a):60s}  {tally}"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("games", type=Path, help="the file run_match.py --games writes")
    parser.add_argument("--speed", type=float, default=6.0, help="plies per second")
    parser.add_argument("--plain", action="store_true", help="one line per game, no board")
    args = parser.parse_args()

    if os.name == "nt":
        os.system("")  # turns on ANSI escape handling in a Windows console
    sys.stdout.reconfigure(encoding="utf-8")

    match = Match()
    follower = Follower(args.games)
    recent: list[Game] = []

    if args.plain:
        while match.ended is None:
            for row in follower.poll():
                game = match.add(row)
                if game:
                    print(plain(match, game), flush=True)
            time.sleep(0.5)
        print("\n" + match.summary)
        return 0

    replay = Replay()
    linger = int(args.speed * 3)
    sys.stdout.write("\x1b[?25l\x1b[2J")
    try:
        while True:
            for row in follower.poll():
                game = match.add(row)
                if game:
                    recent.append(game)
            replay.step(match, linger)
            sys.stdout.write(render(match, replay, recent))
            sys.stdout.flush()
            time.sleep(1.0 / args.speed)
    except KeyboardInterrupt:
        pass
    finally:
        sys.stdout.write(RESET + "\x1b[?25h\n")
    if match.summary:
        print(match.summary)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
