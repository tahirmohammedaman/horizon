"""Shared command-line plumbing for the runners.

Both runners take the same engines, the same book, the same time control and
the same concurrency; only the stopping rule differs. Keeping the argument
handling in one place means a flag added for one is available to the other,
and -- more to the point -- that the two cannot silently disagree about what
`--nodes 20000` means.
"""

from __future__ import annotations

import argparse
import os
import random
from pathlib import Path

from .book import load
from .engine import Engine
from .match import Adjudication
from .book import generate as generate_book

DEFAULT_BOOK = Path(__file__).resolve().parent.parent / "books" / "balanced8.book"


def default_concurrency() -> int:
    """Half the logical CPUs.

    Conservative on purpose. At a fixed node count, over-subscribing costs
    only wall clock; at a fixed *time* it changes the result, because a
    throttled core searches fewer nodes and the harness would be measuring
    the thermal envelope rather than the patch.
    """
    return max(1, (os.cpu_count() or 2) // 2)


def add_common_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("engine_a")
    parser.add_argument("engine_b")

    tc = parser.add_argument_group("time control (pick one)")
    tc.add_argument("--nodes", type=int, help="fixed nodes per move (reproducible)")
    tc.add_argument("--movetime", type=int, help="fixed milliseconds per move")
    tc.add_argument("--depth", type=int, help="fixed depth per move")
    tc.add_argument("--tc", help="a clock, BASE+INC in seconds (60+0.6): each side manages its own time")

    book = parser.add_argument_group("openings")
    book.add_argument("--book", default=str(DEFAULT_BOOK), help="opening book file")
    book.add_argument("--no-book", action="store_true", help="random legal walks instead")
    book.add_argument("--opening-plies", type=int, default=8)
    book.add_argument("--seed", type=int, default=0)

    parser.add_argument("--concurrency", type=int, default=default_concurrency())
    parser.add_argument(
        "--referee",
        help="engine used for legality and terminal state; defaults to engine A",
    )
    parser.add_argument(
        "--option-a", action="append", default=[], metavar="NAME=VALUE",
        help="UCI option for engine A; repeatable",
    )
    parser.add_argument(
        "--option-b", action="append", default=[], metavar="NAME=VALUE",
        help="UCI option for engine B; repeatable",
    )
    parser.add_argument(
        "--adjudicate", action="store_true",
        help="end games early when both engines agree (resign at 1000 cp for 5 moves; "
        "draw within 10 cp for 8 moves after move 40). Record it with the result.",
    )


def adjudication(args) -> Adjudication | None:
    return Adjudication() if args.adjudicate else None


def go_command(args) -> str:
    if args.tc:
        base, _, inc = args.tc.partition("+")
        return f"clock {round(float(base) * 1000)}+{round(float(inc or 0) * 1000)}"
    if args.movetime:
        return f"go movetime {args.movetime}"
    if args.depth:
        return f"go depth {args.depth}"
    return f"go nodes {args.nodes or 20000}"


def parse_options(pairs: list[str]) -> dict[str, str]:
    out: dict[str, str] = {}
    for pair in pairs:
        name, _, value = pair.partition("=")
        out[name] = value
    return out


def openings(args, count: int) -> list[list[str]]:
    """`count` openings, from the book if there is one.

    Shuffled by seed so that two runs with different seeds are not the same
    experiment, and cycled if more are asked for than the book holds -- which
    is what a long sequential test does. Repeating an opening is fine; both
    engines get both sides of it again.
    """
    if args.no_book:
        referee = Engine(args.referee or args.engine_a, name="book")
        try:
            lines, _ = generate_book(
                referee, count, plies=args.opening_plies, max_score=10**9,
                screen="go depth 1", seed=args.seed,
            )
        finally:
            referee.quit()
        return lines

    lines = load(args.book)
    random.Random(args.seed).shuffle(lines)

    if count <= len(lines):
        return lines[:count]

    return [lines[i % len(lines)] for i in range(count)]
