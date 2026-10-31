#!/usr/bin/env python3
"""G16: a line in SAN with the table's distance after every move, for games.md.

    python3 docs/results/raw/g16-print-line.py BIN TB "FEN" "uci uci ..."

SAN comes from the engine's `moves` command and the distance from
`horizon_tablebase probe`: nothing here knows the rules.
"""

import re
import subprocess
import sys

binary, tb, fen, moves = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4].split()
eng = subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)


def ask(line: str, prefix: str) -> list[str]:
    eng.stdin.write(line + "\nisready\n")
    seen = []
    while True:
        out = eng.stdout.readline().strip()
        if out == "readyok":
            return [s for s in seen if s.startswith(prefix)]
        seen.append(out)


def now(played: list[str]) -> str:
    return f"position fen {fen}" + (" moves " + " ".join(played) if played else "")


def fen_after(played: list[str]) -> str:
    eng.stdin.write(now(played) + "\n")
    return ask("d", "Fen")[0].split(":", 1)[1].strip()


def table(position: str) -> str:
    out = subprocess.run([tb, "probe", position], capture_output=True, text=True).stdout
    match = re.search(r"(mate in \d+|draw)", out.splitlines()[0]) if out else None
    return match.group(1) if match else "off the table"


print("start:", table(fen))
played: list[str] = []
for move in moves:
    eng.stdin.write(now(played) + "\n")
    listing = ask("moves", "moves")
    san = re.search(rf"{move}:(\S+)", " ".join(listing))
    played.append(move)
    print(f"{len(played):3} {move} {san.group(1) if san else '?'}\t{table(fen_after(played))}")
eng.stdin.write("quit\n")
