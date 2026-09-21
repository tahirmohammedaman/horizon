#!/usr/bin/env python3
"""Write a tuner's output back into the evaluation's headers.

    scripts/apply_weights.py data/tuned-gen0.h
    scripts/apply_weights.py data/tuned-gen0.h --dry-run

`horizon texel` prints the fitted tables; this puts them where the engine
reads them. Doing it by hand is twenty tables of numbers and one transposed
digit that nobody would ever find -- the kind of mistake that shows up as an
SPRT failing for no reason.

The substitution is positional and structure-preserving: it walks the numeric
tokens of the existing literal in order and replaces them one for one,
keeping the line breaks, the alignment and -- most importantly -- the
comments. The rank labels on the shelter and passed-pawn curves are the
documentation for what those numbers mean, and regenerating the literal
wholesale would quietly delete them.

It refuses rather than guesses: a table whose token count does not match, or
a name it cannot find, is an error, because a partly-applied set of weights
is worse than none.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HEADERS = [
    ROOT / "engine" / "src" / "eval" / "classic" / "psqt.h",
    ROOT / "engine" / "src" / "eval" / "classic" / "terms.h",
]

NUMBER = re.compile(r"-?\d+")


def parse_tuner_output(text: str) -> dict[str, list[int]]:
    """`// Name` followed by numbers, until the next `// Name` or a comment
    block that is prose rather than a heading."""
    tables: dict[str, list[int]] = {}
    current: str | None = None

    for line in text.splitlines():
        stripped = line.strip()

        heading = re.fullmatch(r"//\s*([A-Za-z][A-Za-z0-9]*)", stripped)
        if heading:
            current = heading.group(1)
            tables[current] = []
            continue

        if stripped.startswith("//") or not stripped:
            continue

        if current is not None:
            tables[current].extend(int(n) for n in NUMBER.findall(stripped))

    return {name: values for name, values in tables.items() if values}


def find_body(source: str, name: str) -> tuple[int, int]:
    """The span of the initializer for `name`, braces excluded."""
    opening = re.search(rf"HORIZON_WEIGHTS\(\s*\w+\s*,\s*{re.escape(name)}\s*\)\s*=\s*\{{", source)
    if not opening:
        raise KeyError(name)

    start = opening.end()
    depth = 1
    i = start

    while i < len(source):
        if source[i] == "{":
            depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0:
                return start, i
        i += 1

    raise ValueError(f"unterminated initializer for {name}")


def substitute(body: str, values: list[int]) -> str:
    """Replace the numbers in `body` with `values`, in order.

    Comments are split off first, so a `// rank 7, one square away` is never
    read as a number and never rewritten.
    """
    remaining = list(values)
    out: list[str] = []

    for line in body.splitlines(keepends=True):
        code, sep, comment = line.partition("//")

        def replace(match: re.Match) -> str:
            if not remaining:
                raise ValueError("the header has more numbers than the tuner produced")
            new = str(remaining.pop(0))
            # Keep the column the old number ended in, so the literal still
            # lines up as a board.
            return new.rjust(len(match.group(0)))

        out.append(NUMBER.sub(replace, code) + sep + comment)

    if remaining:
        raise ValueError(f"{len(remaining)} values left over; the header is shorter than expected")

    return "".join(out)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("tuned", help="output of `horizon texel --out`")
    parser.add_argument("--dry-run", action="store_true", help="report, change nothing")
    parser.add_argument(
        "--shrink",
        type=float,
        default=1.0,
        help="apply only this fraction of the way from the current values to the fitted "
             "ones. 0.5 asks whether a fit is pointing the right way and going too far, "
             "which is a different failure from pointing the wrong way.",
    )
    parser.add_argument(
        "--tables",
        help="comma-separated table names to apply; default is all. Applying a subset "
             "is how you find out which half of a fit is carrying it -- see D33.",
    )
    args = parser.parse_args()

    tables = parse_tuner_output(Path(args.tuned).read_text())

    if args.tables:
        wanted = {name.strip() for name in args.tables.split(",")}
        missing = wanted - set(tables)
        if missing:
            print(f"the tuner produced no table called {', '.join(sorted(missing))}",
                  file=sys.stderr)
            return 1
        tables = {name: values for name, values in tables.items() if name in wanted}
    if not tables:
        print(f"no tables found in {args.tuned}", file=sys.stderr)
        return 1

    applied: dict[str, str] = {}
    changes: list[tuple[str, int, int]] = []
    unmatched = set(tables)

    for header in HEADERS:
        source = header.read_text()

        for name, values in tables.items():
            try:
                start, end = find_body(source, name)
            except KeyError:
                continue

            body = source[start:end]
            before = [int(n) for n in NUMBER.findall(re.sub(r"//[^\n]*", "", body))]

            if len(before) != len(values):
                print(
                    f"{name}: the header has {len(before)} values and the tuner produced "
                    f"{len(values)}. Refusing to guess which is which.",
                    file=sys.stderr,
                )
                return 1

            if args.shrink != 1.0:
                values = [
                    int(round(old + args.shrink * (new - old)))
                    for old, new in zip(before, values)
                ]

            source = source[:start] + substitute(body, values) + source[end:]
            moved = sum(1 for a, b in zip(before, values) if a != b)
            changes.append((name, moved, len(values)))
            unmatched.discard(name)

        applied[str(header)] = source

    if unmatched:
        print(f"no table in the headers is called {', '.join(sorted(unmatched))}", file=sys.stderr)
        return 1

    for name, moved, total in changes:
        print(f"  {name:<16} {moved:>4}/{total} values changed")

    if args.dry_run:
        print("\ndry run; nothing written")
        return 0

    for path, text in applied.items():
        Path(path).write_text(text)
    print(f"\nwritten to {', '.join(Path(p).name for p in applied)}")
    print("Now rebuild and SPRT it. A fitted table is a patch like any other.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
