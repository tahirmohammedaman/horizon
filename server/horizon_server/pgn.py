"""PGN output.

Formatting only. The SAN comes from the engine (D5) -- this arranges it into
move numbers, headers and an eighty-column body, and knows nothing about
which moves were legal or why the game ended.
"""

from __future__ import annotations

from datetime import datetime
from typing import Iterable, Sequence

START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"


def _wrap(tokens: Iterable[str], width: int = 80) -> str:
    lines: list[str] = []
    line = ""
    for token in tokens:
        if line and len(line) + 1 + len(token) > width:
            lines.append(line)
            line = token
        else:
            line = f"{line} {token}" if line else token
    if line:
        lines.append(line)
    return "\n".join(lines)


def movetext(san: Sequence[str], result: str, first_move_number: int = 1, black_first: bool = False) -> str:
    """SAN moves as numbered movetext, ending in the result token."""
    tokens: list[str] = []
    number = first_move_number
    index = 0

    if black_first and san:
        tokens.append(f"{number}...")
        tokens.append(san[0])
        number += 1
        index = 1

    while index < len(san):
        tokens.append(f"{number}.")
        tokens.append(san[index])
        if index + 1 < len(san):
            tokens.append(san[index + 1])
        number += 1
        index += 2

    tokens.append(result)
    return _wrap(tokens)


def build(
    *,
    white: str,
    black: str,
    result: str,
    san: Sequence[str],
    start_fen: str = START_FEN,
    event: str = "Horizon",
    site: str = "horizon",
    date: datetime | None = None,
    termination: str = "",
    extra: dict[str, str] | None = None,
) -> str:
    when = (date or datetime.now()).strftime("%Y.%m.%d")

    headers = [
        ("Event", event),
        ("Site", site),
        ("Date", when),
        ("Round", "-"),
        ("White", white),
        ("Black", black),
        ("Result", result),
    ]
    if termination:
        headers.append(("Termination", termination))

    black_first = False
    first_move_number = 1

    if start_fen and start_fen not in ("startpos", START_FEN):
        headers.append(("SetUp", "1"))
        headers.append(("FEN", start_fen))
        fields = start_fen.split()
        black_first = len(fields) > 1 and fields[1] == "b"
        if len(fields) > 5:
            try:
                first_move_number = int(fields[5])
            except ValueError:
                pass

    for key, value in (extra or {}).items():
        headers.append((key, value))

    head = "\n".join(f'[{key} "{value}"]' for key, value in headers)
    return f"{head}\n\n{movetext(san, result, first_move_number, black_first)}\n"
