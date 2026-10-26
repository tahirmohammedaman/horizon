#!/usr/bin/env python3
"""Watch the GPU during training: how busy it is, and how that has gone.

    nvidia-smi --query-gpu=timestamp,utilization.gpu,memory.used,power.draw \\
        --format=csv -l 1 > data/gen1-gpu.csv
    py -3.12 train\\watch_gpu.py data\\gen1-gpu.csv
    python3 train/watch_gpu.py --replay docs/results/raw/g4-probe-gpu-before.csv
    python3 train/watch_gpu.py --sweep docs/results/raw/g4-probe-workers.log --ceiling 728531

Follows the CSV `nvidia-smi -l` writes (a `timestamp, utilization.gpu [%],
memory.used [MiB], power.draw [W]` header, then a row per sample) and
draws the latest utilization, its history, memory and power. It reads the
file and nothing else, so it costs the run nothing.

`--replay` plays a finished CSV back at the speed it was sampled (or
`--speed` times faster), for the video (D47); the header says it is a
replay. `--sweep` draws a DataLoader-workers sweep as written by the G4
probe (`== workers N` blocks of epoch lines, then `gpu util mean N%`):
one row per worker count, the GPU's mean utilization and the last epoch's
pos/s, against `--ceiling` (the GPU step alone) if given.

Needs Python 3.10+ and no packages; it runs on Windows too.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import sys
import time
from datetime import datetime
from pathlib import Path

BLOCKS = " ▁▂▃▄▅▆▇█"
RESET = "\x1b[0m"
BOLD = "\x1b[1m"
DIM = "\x1b[2m"
GREEN = "\x1b[32m"
RED = "\x1b[31m"
YELLOW = "\x1b[33m"
CYAN = "\x1b[36m"

ROW = re.compile(r"^(\d{4}/\d\d/\d\d \d\d:\d\d:\d\d(?:\.\d+)?),\s*(\d+) %,\s*(\d+) MiB,\s*([\d.]+) W")
WORKERS = re.compile(r"^== workers (\d+)")
EPOCH = re.compile(r"^epoch\s+(\d+)\s.*?([\d,]+) pos/s")
UTIL = re.compile(r"^gpu util mean (\d+)%")


def samples(text: str) -> list[tuple[datetime, int, int, float]]:
    out = []
    for line in text.splitlines():
        if m := ROW.match(line.strip()):
            stamp = m.group(1)
            fmt = "%Y/%m/%d %H:%M:%S.%f" if "." in stamp else "%Y/%m/%d %H:%M:%S"
            out.append((datetime.strptime(stamp, fmt), int(m.group(2)), int(m.group(3)),
                        float(m.group(4))))
    return out


def colour(util: float) -> str:
    return GREEN if util >= 70 else YELLOW if util >= 30 else RED


def bar(fraction: float, width: int, col: str) -> str:
    filled = round(width * max(0.0, min(1.0, fraction)))
    return f"{col}{'█' * filled}{DIM}{'░' * (width - filled)}{RESET}"


def history(values: list[int], width: int, height: int, slots: int) -> list[str]:
    """Utilization over time, the latest on the right, on a fixed 0–100%
    scale; each sample `width // slots` columns wide."""
    col = max(1, width // max(1, slots))
    values = values[-(width // col):]
    rows = []
    for r in range(height, 0, -1):
        cells = "".join(f"{colour(v)}{BLOCKS[max(0, min(8, round(v / 100 * height * 8) - (r - 1) * 8))] * col}"
                        for v in values)
        label = "100%" if r == height else "0%" if r == 1 else ""
        rows.append(f" {DIM}{label:>5}{RESET} {cells}{RESET}")
    return rows


def render(rows, width: int, source: str, banner: str = "", slots: int = 0,
           height: int = 40) -> str:
    out = [f"{BOLD}GPU{RESET}  {DIM}{source}{RESET}" + (f"   {YELLOW}{banner}{RESET}" if banner else ""), ""]
    if not rows:
        out.append("  Waiting for the first sample…")
        return "\n".join(out)
    when, util, mem, power = rows[-1]
    utils = [r[1] for r in rows]
    mean = sum(utils) / len(utils)
    idle = sum(1 for u in utils if u == 0)
    bar_w = max(20, min(width - 30, 80))
    out.append(f" {BOLD}busy{RESET}  {bar(util / 100, bar_w, colour(util))} {BOLD}{util:3d}%{RESET}")
    out.append("")
    out.append(f" {DIM}mean{RESET}  {bar(mean / 100, bar_w, colour(mean))} {mean:5.1f}%")
    out.append("")
    out.append(f" memory {mem:,} MiB    power {power:.1f} W    "
               f"{DIM}{when:%Y-%m-%d %H:%M:%S}   {len(rows)} samples, "
               f"{idle} at 0%{RESET}")
    out.append("")
    out.append(f" {CYAN}utilization{RESET} {DIM}by sample, latest on the right{RESET}")
    plot_w = max(10, min(width - 10, 120))
    out.extend(history(utils, plot_w, max(6, height - len(out) - 1), slots or plot_w))
    return "\n".join(out)


def sweep(text: str) -> list[tuple[int, int | None, float | None]]:
    """(workers, mean GPU utilization %, the last epoch's pos/s) per block."""
    out: list[list] = []
    for line in text.splitlines():
        line = line.strip()
        if m := WORKERS.match(line):
            out.append([int(m.group(1)), None, None])
        elif out and (m := EPOCH.match(line)):
            out[-1][2] = float(m.group(2).replace(",", ""))
        elif out and (m := UTIL.match(line)):
            out[-1][1] = int(m.group(1))
    return [tuple(r) for r in out]


def render_sweep(rows, shown: int, width: int, source: str, ceiling: float | None) -> str:
    top = ceiling or max((r[2] or 0) for r in rows) or 1.0
    bar_w = max(12, min((width - 40) // 2, 40))
    out = [f"{BOLD}GPU vs data loading{RESET}  {DIM}{source}{RESET}", "",
           f" {DIM}workers   GPU busy (mean of the run){' ' * (bar_w - 22)}   training speed (last epoch){RESET}"]
    for workers, util, rate in rows[:shown]:
        u = f"{bar((util or 0) / 100, bar_w, colour(util or 0))} {util if util is not None else '?':>3}%"
        r = f"{bar((rate or 0) / top, bar_w, CYAN)} {rate or 0:>9,.0f} pos/s"
        out.append(f" {BOLD}{workers:>7}{RESET}   {u}   {r}")
        out.append("")
    if ceiling:
        out.append(f" {DIM}full speed bars = {ceiling:,.0f} pos/s, the GPU step alone with no data to wait for{RESET}")
    if shown == len(rows) and rows:
        first, best = rows[0], max(rows, key=lambda r: r[2] or 0)
        if first[2] and best[2]:
            out.append("")
            out.append(f" {BOLD}{best[0]} workers: {best[2] / first[2]:.1f}× the speed of none{RESET}")
    return "\n".join(out)


def draw(screen: str) -> None:
    sys.stdout.write("\x1b[H" + "\n".join(line + "\x1b[K" for line in screen.split("\n")) + "\x1b[J")
    sys.stdout.flush()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("csv", type=Path, nargs="?", help="the CSV nvidia-smi -l writes")
    parser.add_argument("--every", type=float, default=1.0, help="seconds between reads")
    parser.add_argument("--replay", type=Path, metavar="CSV", help="play a finished CSV back")
    parser.add_argument("--speed", type=float, default=1.0, help="replay this many times faster")
    parser.add_argument("--sweep", type=Path, metavar="LOG", help="draw a workers sweep")
    parser.add_argument("--ceiling", type=float, help="pos/s of the GPU step alone, for --sweep")
    parser.add_argument("--step", type=float, default=2.5, help="seconds per row, for --sweep")
    args = parser.parse_args()
    if not (args.csv or args.replay or args.sweep):
        parser.error("give a CSV, --replay CSV or --sweep LOG")

    if os.name == "nt":
        os.system("")  # turns on ANSI escape handling in a Windows console
    sys.stdout.reconfigure(encoding="utf-8")
    width = lambda: shutil.get_terminal_size((100, 40)).columns  # noqa: E731
    height = lambda: shutil.get_terminal_size((100, 40)).lines  # noqa: E731
    sys.stdout.write("\x1b[?25l\x1b[2J")
    try:
        if args.sweep:
            rows = sweep(args.sweep.read_text(encoding="utf-8", errors="replace"))
            for shown in range(len(rows) + 1):
                draw(render_sweep(rows, shown, width(), args.sweep.name, args.ceiling))
                time.sleep(args.step)
            time.sleep(3)
        elif args.replay:
            rows = samples(args.replay.read_text(encoding="utf-8", errors="replace"))
            banner = f"replay{f' ×{args.speed:g}' if args.speed != 1 else ''} of recorded samples"
            begin, shown = time.monotonic(), 0
            while shown < len(rows):
                elapsed = (time.monotonic() - begin) * args.speed
                while shown < len(rows) and (rows[shown][0] - rows[0][0]).total_seconds() <= elapsed:
                    shown += 1
                draw(render(rows[:shown], width(), args.replay.name, banner, len(rows), height()))
                time.sleep(0.1)
            time.sleep(3)
        else:
            while True:
                try:
                    rows = samples(args.csv.read_text(encoding="utf-8", errors="replace"))
                except FileNotFoundError:
                    rows = []
                draw(render(rows, width(), args.csv.name, height=height()))
                time.sleep(args.every)
    except KeyboardInterrupt:
        pass
    finally:
        sys.stdout.write(RESET + "\x1b[?25h\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
