#!/usr/bin/env python3
"""Watch a training run: the loss curves, the speed, and when it will end.

    py -3.12 train\\watch_train.py data\\gen1-train.log [--plain] [--once]

Follows the log a training launcher writes (`data/gen0.ps1`, `gen1.ps1`):
the trainer's `epoch N  train ...  valid ...  lr ...  N pos/s` lines between
the launcher's `== <time> start: <command>` / `stopped` / `exit N` lines. It
reads the file and nothing else, so it costs the run nothing, and it can be
started and stopped at any point.

The ETA is wall time per epoch since the last start (validation and
checkpoints included), measured to the log's last write; before the first
epoch of a start it falls back to the pos/s of the epochs so far.

`--plain` prints one line per epoch instead, `--once` draws the screen once
and exits. `--replay SECONDS` plays a finished log back as a time-lapse of
that length, for the video (D47): the training time is compressed evenly,
each stop is a short pause, and the header says it is a replay. The
launcher stamps only starts and stops, so the epochs of one start are
spread evenly between its stamps, the same assumption the ETA makes.
Needs Python 3.10+ and no packages; it runs on Windows too.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import sys
import time
from dataclasses import dataclass, field
from datetime import datetime, timedelta
from pathlib import Path

BLOCKS = " ▁▂▃▄▅▆▇█"
RESET = "\x1b[0m"
BOLD = "\x1b[1m"
DIM = "\x1b[2m"
GREEN = "\x1b[32m"
RED = "\x1b[31m"
YELLOW = "\x1b[33m"
CYAN = "\x1b[36m"

EPOCH = re.compile(r"^epoch\s+(\d+)\s+train (\S+)\s+valid (\S+)\s+lr (\S+)\s+([\d,]+) pos/s")
EVENT = re.compile(r"^== (\S+) (.*)$")
DEFAULT_BATCHES, DEFAULT_BATCH = 6104, 16384  # train.py's defaults


@dataclass
class Epoch:
    number: int
    train: float
    valid: float
    lr: float
    rate: float


@dataclass
class Run:
    """Everything the log says so far. Re-read whole each time: it is small."""

    command: str = ""
    target: int = 0  # --epochs
    positions: int = DEFAULT_BATCHES * DEFAULT_BATCH  # per epoch
    started: datetime | None = None  # the latest start
    first_started: datetime | None = None
    since_start: int = 0  # epochs logged since the latest start
    state: str = "waiting"  # running | stopped | finished | died
    epochs: dict[int, Epoch] = field(default_factory=dict)  # a resume repeats none
    trained: float = 0.0  # seconds between each start and its stop or exit
    ended: datetime | None = None  # the latest stop or exit
    events: list[str] = field(default_factory=list)
    net: str = ""

    @property
    def series(self) -> list[Epoch]:
        return [self.epochs[k] for k in sorted(self.epochs)]

    @property
    def last(self) -> Epoch | None:
        return self.epochs[max(self.epochs)] if self.epochs else None


def flag(command: str, name: str, default: int) -> int:
    m = re.search(rf"{name}\s+(\d+)", command)
    return int(m.group(1)) if m else default


def parse(text: str) -> Run:
    run = Run()
    for line in text.splitlines():
        line = line.strip()
        if m := EPOCH.match(line):
            n = int(m.group(1))
            run.epochs[n] = Epoch(n, float(m.group(2)), float(m.group(3)), float(m.group(4)),
                                  float(m.group(5).replace(",", "")))
            run.since_start += 1
        elif m := EVENT.match(line):
            stamp, what = m.groups()
            run.events.append(f"{stamp.replace('T', ' ')}  {what[:70]}")
            try:
                when = datetime.fromisoformat(stamp).replace(tzinfo=None)
            except ValueError:
                when = None
            if when and run.started and run.state == "running" and not what.startswith("start:"):
                run.trained += (when - run.started).total_seconds()
            if what.startswith("start:"):
                run.command = what[len("start:"):].strip()
                run.target = flag(run.command, "--epochs", run.target)
                run.positions = (flag(run.command, "--batches", DEFAULT_BATCHES)
                                 * flag(run.command, "--batch", DEFAULT_BATCH))
                run.started, run.since_start, run.state = when, 0, "running"
                run.first_started = run.first_started or when
            elif what.startswith("stopped"):
                run.state, run.ended = "stopped", when
            elif what.startswith("exit"):
                run.state = "finished" if what.strip() == "exit 0" else "died"
                run.ended = when
        elif line.startswith("wrote "):
            run.net = line[len("wrote "):]
    return run


def seconds_per_epoch(run: Run, now: datetime) -> float | None:
    """Wall time per epoch since the latest start, or from pos/s."""
    if run.started and run.since_start:
        return max(0.0, (now - run.started).total_seconds()) / run.since_start
    recent = run.series[-10:]
    if recent:
        return run.positions / (sum(e.rate for e in recent) / len(recent))
    return None


def clock(seconds: float) -> str:
    m, s = divmod(int(seconds), 60)
    h, m = divmod(m, 60)
    return f"{h}h{m:02d}m" if h else f"{m}m{s:02d}s"


def bucket(values: list[float], width: int) -> list[float]:
    """At most `width` points, each the mean of its share of `values`."""
    if len(values) <= width:
        return values
    out = []
    for i in range(width):
        part = values[i * len(values) // width:(i + 1) * len(values) // width]
        out.append(sum(part) / len(part))
    return out


def chart(values: list[float], width: int, height: int, colour: str,
          fmt: str = "{:.6f}") -> list[str]:
    """A bar chart, `height` rows, with the scale on the left.

    The top of the scale is the 95th percentile rather than the maximum, so
    the first epochs' drop does not flatten everything after it; bars above
    it are drawn full.
    """
    if not values:
        return []
    points = bucket(values, width)
    ranked = sorted(values)
    top = ranked[min(len(ranked) - 1, int(0.95 * len(ranked)))]
    low = ranked[0]
    span = (top - low) or abs(top) or 1.0
    levels = [min(height * 8, max(1, round((v - low) / span * (height * 8 - 1)) + 1))
              for v in points]
    rows = []
    for r in range(height, 0, -1):
        cells = "".join(BLOCKS[max(0, min(8, lv - (r - 1) * 8))] for lv in levels)
        label = fmt.format(top) if r == height else fmt.format(low) if r == 1 else ""
        rows.append(f" {DIM}{label:>9}{RESET} {colour}{cells}{RESET}")
    return rows


def best(series: list[Epoch], key) -> Epoch:
    return min(series, key=key)


def render(run: Run, mtime: float, width: int, now: datetime | None = None,
           banner: str = "") -> str:
    # Measured to the log's last write: that is when the last epoch ended,
    # and "now" would count the epoch in progress as done.
    measured = datetime.fromtimestamp(mtime)
    now = now or datetime.now()
    out = []
    state_colour = {"running": GREEN, "finished": CYAN, "died": RED}.get(run.state, YELLOW)
    out.append(f"{BOLD}Training{RESET}  {state_colour}{run.state}{RESET}"
               + (f"   {DIM}last write {clock((now - measured).total_seconds())} ago{RESET}"
                  if run.state == "running" else "")
               + (f"   {YELLOW}{banner}{RESET}" if banner else ""))
    out.append(f" {DIM}{run.command[: width - 2]}{RESET}")
    out.append("")

    last = run.last
    if last is None:
        out.append("  Waiting for the first epoch…")
        return "\n".join(out)

    series = run.series
    per = seconds_per_epoch(run, measured)
    target = run.target or last.number
    done = last.number / target if target else 0
    bar_w = 30
    filled = round(bar_w * min(1.0, done))
    eta = ""
    if per and run.state in ("running", "stopped") and last.number < target:
        eta = f"   ETA {clock(per * (target - last.number))}"
        if run.state == "running":
            eta += f" (≈{clock(per)} per epoch)"
    out.append(f" Epoch {BOLD}{last.number}{RESET} / {target}   "
               f"{CYAN}{'█' * filled}{DIM}{'░' * (bar_w - filled)}{RESET} {100 * done:.0f}%{eta}")

    rates = [e.rate for e in series[-10:]]
    out.append(f" Speed {last.rate:,.0f} pos/s   {DIM}mean of last {len(rates)}: "
               f"{sum(rates) / len(rates):,.0f}   lr {last.lr:.2e}{RESET}")
    bt, bv = best(series, lambda e: e.train), best(series, lambda e: e.valid)
    out.append(f" {YELLOW}train{RESET} {last.train:.6f}  {DIM}best {bt.train:.6f} @ {bt.number}{RESET}"
               f"    {CYAN}valid{RESET} {last.valid:.6f}  {DIM}best {bv.valid:.6f} @ {bv.number}{RESET}")
    if run.first_started:
        running = run.state == "running"
        until = now if running else (run.ended or measured)
        trained = run.trained + ((now - run.started).total_seconds()
                                 if running and run.started else 0.0)
        out.append(f" {DIM}from {run.first_started:%Y-%m-%d %H:%M}"
                   + ("" if running else f" to {until:%Y-%m-%d %H:%M}")
                   + f": trained {clock(trained)} of {clock((until - run.first_started).total_seconds())}"
                   + f" elapsed{RESET}")
    out.append("")

    plot_w = max(10, min(width - 14, 120))
    out.append(f" {CYAN}valid loss{RESET} {DIM}by epoch, 1–{last.number}{RESET}")
    out.extend(chart([e.valid for e in series], plot_w, 7, CYAN))
    out.append(f" {YELLOW}train loss{RESET}")
    out.extend(chart([e.train for e in series], plot_w, 5, YELLOW))
    out.append(f" {DIM}pos/s{RESET}")
    out.extend(chart([e.rate for e in series], plot_w, 2, GREEN, "{:,.0f}"))
    out.append("")
    out.append(f" {BOLD}Launcher{RESET}")
    out.extend(f"   {DIM}{e}{RESET}" for e in run.events[-5:])
    if run.net:
        out.append(f"   {CYAN}wrote {run.net}{RESET}")
    return "\n".join(out)


def plain_line(run: Run, epoch: Epoch, mtime: float) -> str:
    per = seconds_per_epoch(run, datetime.fromtimestamp(mtime))
    left = (run.target or epoch.number) - epoch.number
    live = run.state == "running" and epoch is run.last
    eta = f"  ETA {clock(per * left)}" if live and per and left > 0 else ""
    return (f"epoch {epoch.number:4d}/{run.target}  train {epoch.train:.6f}  valid {epoch.valid:.6f}"
            f"  {epoch.rate:,.0f} pos/s{eta}")


def timeline(text: str) -> list[tuple[datetime, str]]:
    """Each line of a log with the time it was written, as far as the log
    tells: launcher lines carry their own stamp; the epochs between two
    stamps are spread evenly between them; other lines take the time of
    the line before (a start, or the last epoch)."""
    out: list[tuple[datetime, str]] = []
    pending: list[str] = []
    last: datetime | None = None

    def flush(until: datetime) -> None:
        epochs = sum(1 for line in pending if EPOCH.match(line.strip()))
        when, k = last or until, 0
        for line in pending:
            if EPOCH.match(line.strip()):
                k += 1
                when = (last or until) + (until - (last or until)) * k / epochs
            out.append((when, line))
        pending.clear()

    for line in text.splitlines():
        m = EVENT.match(line.strip())
        try:
            when = datetime.fromisoformat(m.group(1)).replace(tzinfo=None) if m else None
        except ValueError:
            when = None
        if when is None:
            pending.append(line)
            continue
        flush(when)
        out.append((when, line))
        last = when
    if pending and last:
        flush(last)
    return out


def replay(log: Path, seconds: float, every: float) -> None:
    """Play a finished log back in `seconds`: running time compressed
    evenly, each gap between a stop and the next start a short pause."""
    lines = timeline(log.read_text(encoding="utf-8", errors="replace"))
    pause = 1.5
    running, total, t0, starts = False, 0.0, None, 0
    for when, line in lines:  # the training time, to set the scale
        if running and t0:
            total += (when - t0).total_seconds()
        if m := EVENT.match(line.strip()):
            running = m.group(2).startswith("start:")
            starts += running
        t0 = when
    scale = max(1e-9, seconds - pause * max(0, starts - 1)) / max(1.0, total)  # real s per log s

    offsets, real, running, t0 = [], 0.0, False, None
    for when, line in lines:
        if t0 is not None:
            real += (when - t0).total_seconds() * scale if running else (pause if when > t0 else 0.0)
        offsets.append(real)
        m = EVENT.match(line.strip())
        if m:
            running = m.group(2).startswith("start:")
        t0 = when
    banner = f"replay ×{1 / scale:,.0f} of {log.name}"

    sys.stdout.write("\x1b[?25l\x1b[2J")
    begin, shown = time.monotonic(), 0
    while True:
        elapsed = time.monotonic() - begin
        while shown < len(lines) and offsets[shown] <= elapsed:
            shown += 1
        if shown:
            run = parse("\n".join(line for _, line in lines[:shown]))
            when, at = lines[shown - 1][0], offsets[shown - 1]
            now = when + timedelta(seconds=(elapsed - at) / scale) if run.state == "running" else when
            screen = render(run, when.timestamp(), shutil.get_terminal_size((100, 40)).columns,
                            now=now, banner=banner)
            sys.stdout.write("\x1b[H" + "\n".join(line + "\x1b[K" for line in screen.split("\n"))
                             + "\x1b[J")
            sys.stdout.flush()
        if shown == len(lines) and elapsed > offsets[-1] + 5:
            break
        time.sleep(every)
    sys.stdout.write(RESET + "\x1b[?25h\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("log", type=Path, help="the launcher's log, e.g. data/gen1-train.log")
    parser.add_argument("--plain", action="store_true", help="one line per epoch")
    parser.add_argument("--once", action="store_true", help="draw once and exit")
    parser.add_argument("--every", type=float, default=5.0, help="seconds between reads")
    parser.add_argument("--replay", type=float, metavar="SECONDS",
                        help="play a finished log back as a time-lapse this long")
    args = parser.parse_args()

    if os.name == "nt":
        os.system("")  # turns on ANSI escape handling in a Windows console
    sys.stdout.reconfigure(encoding="utf-8")

    def read() -> tuple[Run, float]:
        try:
            return (parse(args.log.read_text(encoding="utf-8", errors="replace")),
                    args.log.stat().st_mtime)
        except FileNotFoundError:
            return Run(), time.time()

    if args.replay:
        replay(args.log, args.replay, min(args.every, 0.2))
        return 0

    if args.plain:
        shown = 0
        while True:
            run, mtime = read()
            for epoch in run.series:
                if epoch.number > shown:
                    print(plain_line(run, epoch, mtime), flush=True)
                    shown = epoch.number
            if args.once or run.state in ("finished", "died"):
                return 0
            time.sleep(args.every)

    if args.once:
        run, mtime = read()
        print(render(run, mtime, shutil.get_terminal_size((100, 40)).columns))
        return 0

    sys.stdout.write("\x1b[?25l\x1b[2J")
    try:
        while True:
            run, mtime = read()
            width = shutil.get_terminal_size((100, 40)).columns
            screen = render(run, mtime, width)
            sys.stdout.write("\x1b[H" + "\n".join(line + "\x1b[K" for line in screen.split("\n"))
                             + "\x1b[J")
            sys.stdout.flush()
            time.sleep(args.every)
    except KeyboardInterrupt:
        pass
    finally:
        sys.stdout.write(RESET + "\x1b[?25h\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
