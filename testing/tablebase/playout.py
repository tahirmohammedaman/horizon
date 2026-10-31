#!/usr/bin/env python3
"""Play endings out with one engine on both sides, keeping every move (G16).

    python3 testing/tablebase/playout.py BIN LABEL NODES OUT.tsv STARTS...

LABEL is `classic`, or a net name: gen0, gen1, gen2 load nets/<name>/final.hnn.
STARTS use the format of docs/results/raw/g10-datagen-shuffle-starts.txt, and
the method is raw/g10-datagen-playout.py's (fixed nodes, `ucinewgame` per game,
the engine's `status` ends a game), so its logs should reproduce. That script
kept only game lengths. Rules are the engine's; there is no chess in here.

OUT holds one game a row: id, fen, uci moves, result, set, signature. The first
three columns are what `horizon_tablebase grade` reads.
"""

import subprocess
import sys


def main() -> None:
    binary, label, nodes, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
    eng = subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)

    def send(line: str) -> None:
        eng.stdin.write(line + "\n")

    def until(prefix: str) -> list[str]:
        seen = []
        while True:
            line = eng.stdout.readline()
            if not line:
                raise SystemExit(f"{label}: the engine went away")
            seen.append(line.strip())
            if line.startswith(prefix):
                return seen

    send("uci")
    until("uciok")
    if label != "classic":
        # EvalFile first: the other order silently stays Classic (G13).
        send(f"setoption name EvalFile value nets/{label}/final.hnn")
        send("setoption name EvalMode value NNUE")
        send("isready")
        if not any("eval NNUE net" in line for line in until("readyok")):
            raise SystemExit(f"{label}: the engine did not confirm the net")
    else:
        send("setoption name EvalMode value Classic")
        send("isready")
        until("readyok")

    with open(out, "w", encoding="ascii") as f:
        for path in sys.argv[5:]:
            for row in open(path, encoding="ascii"):
                number, reason, _edge, sig, _, fen = row.rstrip("\n").split("|")
                send("ucinewgame")
                moves: list[str] = []
                while True:
                    send(f"position fen {fen}" + (" moves " + " ".join(moves) if moves else ""))
                    send("status")
                    result = until("status")[-1].split(" result ")[1].split()[0]
                    if result != "none":
                        break
                    send(f"go nodes {nodes}")
                    moves.append(until("bestmove")[-1].split()[1])
                f.write(f"{number}\t{fen}\t{' '.join(moves)}\t{result}\t{reason}\t{sig}\n")
                f.flush()
    send("quit")


if __name__ == "__main__":
    main()
