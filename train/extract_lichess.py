#!/usr/bin/env python3
"""Stream the Lichess evaluation database into packed training records.

    train/extract_lichess.py lichess_db_eval.jsonl.zst --out data/lichess.bin
    train/extract_lichess.py https://database.lichess.org/lichess_db_eval.jsonl.zst \\
        --out data/lichess.bin --limit 100000000

Reads a local file or a URL, decompressing as it goes, so the compressed file
never has to exist on disk. Per position (SPEC 8.2, stage 1):

  - take the deepest evaluation, breaking ties by nodes searched, and its
    first principal variation;
  - drop mate scores (clamped, they would teach the net that a mate is worth
    a fixed number of centipawns -- see --keep-mates);
  - hand `<fen> ; <cp> ; <first move>` to `horizon pack`.

Everything that needs the rules of chess -- is the side to move in check, is
the best move a capture or a promotion, how many pieces are left -- is
decided by the engine inside `horizon pack`, not here (D5). This script only
knows JSON.

The database is keyed by position, so it has no duplicates to remove. It
also has no games, so every record's result is "unknown", and the trainer
trains those on the score alone.
"""

from __future__ import annotations

import argparse
import io
import json
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

import zstandard

ROOT = Path(__file__).resolve().parent.parent


def open_stream(source: str):
    if source.startswith(("http://", "https://")):
        raw = urllib.request.urlopen(source)  # noqa: S310 -- the user names the URL
    else:
        raw = open(source, "rb")
    reader = zstandard.ZstdDecompressor(max_window_size=2**31).stream_reader(raw)
    return io.TextIOWrapper(reader, encoding="utf-8")


def best_line(entry: dict) -> tuple[int | None, int | None, str | None]:
    """(cp, mate, first move) from the deepest evaluation."""
    evals = entry.get("evals") or []
    if not evals:
        return None, None, None
    best = max(evals, key=lambda e: (e.get("depth", 0), e.get("knodes", 0)))
    pvs = best.get("pvs") or []
    if not pvs:
        return None, None, None
    pv = pvs[0]
    line = pv.get("line", "")
    return pv.get("cp"), pv.get("mate"), line.split()[0] if line else None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source", help="a .jsonl.zst file or URL")
    ap.add_argument("--out", required=True)
    ap.add_argument("--engine", default=str(ROOT / "build" / "Release" / "horizon"))
    ap.add_argument("--limit", type=int, default=0, help="stop after this many input positions")
    ap.add_argument("--keep-mates", type=int, default=0, metavar="CP",
                    help="keep mate scores, clamped to +-CP (default: drop them)")
    ap.add_argument("--min-pieces", type=int, default=6)
    ap.add_argument("--max-score", type=int, default=3000)
    args = ap.parse_args()

    pack = subprocess.Popen(
        [args.engine, "pack", "--out", args.out, "--min-pieces", str(args.min_pieces),
         "--max-score", str(args.max_score)],
        stdin=subprocess.PIPE, text=True, bufsize=1 << 20,
    )

    seen = mates = unusable = 0
    start = time.time()
    try:
        for raw in open_stream(args.source):
            if args.limit and seen >= args.limit:
                break
            seen += 1
            try:
                entry = json.loads(raw)
            except json.JSONDecodeError:
                # The last line of a truncated stream, typically.
                unusable += 1
                continue

            cp, mate, move = best_line(entry)
            if mate is not None:
                mates += 1
                if not args.keep_mates:
                    continue
                cp = args.keep_mates if mate > 0 else -args.keep_mates
            if cp is None or move is None:
                unusable += 1
                continue

            # Lichess scores are from White's side, which is what `pack` wants.
            pack.stdin.write(f"{entry['fen']} ; {cp} ; {move}\n")

            if seen % 1_000_000 == 0:
                rate = seen / (time.time() - start)
                print(f"{seen:,} positions read, {rate:,.0f}/s", file=sys.stderr, flush=True)
    except (zstandard.ZstdError, EOFError) as e:
        print(f"stream ended early: {e}", file=sys.stderr)
    finally:
        pack.stdin.close()
        pack.wait()

    print(f"{seen:,} read; {mates:,} mate scores {'clamped' if args.keep_mates else 'dropped'}; "
          f"{unusable:,} unusable; the engine's filter counts are above", file=sys.stderr)
    return pack.returncode


if __name__ == "__main__":
    sys.exit(main())
