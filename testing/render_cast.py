#!/usr/bin/env python3
"""Render a terminal recording to video frames, for the showcase video (D47).

    testing/render_cast.py CLIP.cast[.gz] OUTDIR [--until SECONDS]

`testing/record_run.sh` records a run with `asciinema rec --headless`, which
keeps every byte the program wrote and when, without touching a screen.
This replays those bytes through a terminal emulator (pyte) and draws the
screen with Pillow each time it changes, sampled at --fps, into
OUTDIR/f000000.png ... plus OUTDIR/frames.txt, an ffmpeg concat list that
keeps each frame on screen for exactly as long as the terminal stayed that
way. So the video runs in real time, whatever the drawing cost, and a cast
can be drawn again later at another size.

The look is fixed on purpose, so every clip in the video matches: 2560x1440,
JetBrains Mono (DejaVu Sans Mono for what it lacks, chess pieces drawn
larger), a dark theme, the grid centred. `record_run.sh` encodes the frames.

Needs python3-pyte, python3-pillow, jetbrains-mono-fonts-all,
dejavu-sans-mono-fonts and fontconfig (Fedora names).
"""

from __future__ import annotations

import argparse
import gzip
import json
import os
import subprocess
import sys

import pyte
from PIL import Image, ImageDraw, ImageFont

BG = (16, 18, 22)
FG = (216, 222, 233)
ANSI = {  # normal, bright
    'black': ((40, 44, 52), (92, 99, 112)),
    'red': ((224, 108, 117), (240, 128, 136)),
    'green': ((152, 195, 121), (170, 215, 140)),
    'brown': ((229, 192, 123), (240, 210, 140)),
    'yellow': ((229, 192, 123), (240, 210, 140)),
    'blue': ((97, 175, 239), (120, 190, 250)),
    'magenta': ((198, 120, 221), (215, 140, 235)),
    'cyan': ((86, 182, 194), (110, 200, 210)),
    'white': ((200, 204, 212), (240, 242, 245)),
}
PIECES = range(0x2654, 0x2660)
# Block elements as (top, bottom, % of foreground): drawn as rectangles, so
# a bar made of them has no seams between cells.
BLOCK_FILL = {ch: (1 - k / 8, 1, 100) for k, ch in enumerate('▁▂▃▄▅▆▇█', start=1)}
BLOCK_FILL.update({'▀': (0, 0.5, 100), '░': (0, 1, 25), '▒': (0, 1, 50), '▓': (0, 1, 75)})
LINE = 1.3  # line height, in font sizes


class Screen(pyte.Screen):
    """pyte drops SGR 2 (dim), which the viewers use for secondary text;
    keep it in the blink flag, which nothing here uses."""

    def select_graphic_rendition(self, *attrs, **kw):
        super().select_graphic_rendition(*attrs, **kw)
        for a in attrs:
            if a == 2:
                self.cursor.attrs = self.cursor.attrs._replace(blink=True)
            elif a == 22:
                self.cursor.attrs = self.cursor.attrs._replace(blink=False)

    def report_device_status(self, *args, **kw):
        pass  # a recording has no one to answer (and pyte trips on tmux's)


def font_path(pattern: str) -> str:
    return subprocess.run(['fc-match', '-f', '%{file}', pattern],
                          capture_output=True, text=True, check=True).stdout


def charset(path: str) -> set[int]:
    """The code points a font file covers, from fc-query."""
    out = subprocess.run(['fc-query', '-f', '%{charset}', path],
                         capture_output=True, text=True, check=True).stdout
    cps: set[int] = set()
    for part in out.split():
        a, _, b = part.partition('-')
        cps.update(range(int(a, 16), int(b or a, 16) + 1))
    return cps


def colour(c: str, bright: bool, default):
    if c == 'default':
        return default
    if c in ANSI:
        return ANSI[c][1 if bright else 0]
    if c.startswith('bright') and c[6:] in ANSI:
        return ANSI[c[6:]][1]
    try:
        return tuple(int(c[i:i + 2], 16) for i in (0, 2, 4))
    except ValueError:
        return default


def read_cast(path: str):
    """(cols, rows, [(seconds, output)]) from an asciicast v2 or v3 file."""
    opener = gzip.open if path.endswith('.gz') else open
    with opener(path, 'rt', encoding='utf-8') as f:
        header = json.loads(f.readline())
        v3 = header.get('version') == 3
        if v3:
            cols, rows = header['term']['cols'], header['term']['rows']
        else:
            cols, rows = header['width'], header['height']
        events, t = [], 0.0
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            ts, kind, data = json.loads(line)[:3]
            t = t + ts if v3 else ts  # v3 stores intervals, v2 times
            if kind == 'o':
                events.append((t, data))
    return cols, rows, events


class Painter:
    def __init__(self, cols: int, rows: int, width: int, height: int):
        self.cols, self.rows, self.width, self.height = cols, rows, width, height
        reg = font_path('JetBrains Mono:regular')
        fallback = font_path('DejaVu Sans Mono')
        self.covered = charset(reg)
        adv = ImageFont.truetype(reg, 100).getlength('M') / 100
        pad = width // 40
        size = int(min((width - 2 * pad) / (cols * adv), (height - 2 * pad) / (rows * LINE)))
        self.fonts = {False: ImageFont.truetype(reg, size),
                      True: ImageFont.truetype(font_path('JetBrains Mono:bold'), size)}
        self.fallback = ImageFont.truetype(fallback, size)
        self.pieces = ImageFont.truetype(fallback, int(size * 1.6))
        self.size = size
        self.cw, self.ch = self.fonts[False].getlength('M'), round(size * LINE)
        self.x0 = (width - cols * self.cw) / 2
        self.y0 = (height - rows * self.ch) / 2
        self.baseline = (self.ch - size) / 2 + self.fonts[False].getmetrics()[0]

    def draw(self, screen: pyte.Screen) -> Image.Image:
        img = Image.new('RGB', (self.width, self.height), BG)
        d = ImageDraw.Draw(img)
        cw, ch = self.cw, self.ch
        for y in range(self.rows):
            line = screen.buffer[y]
            for x in range(self.cols):
                c = line[x]
                fg, bg = colour(c.fg, c.bold, FG), colour(c.bg, False, BG)
                if c.blink:  # dim
                    fg = tuple((a * 11 + b * 9) // 20 for a, b in zip(fg, bg))
                if c.reverse:
                    fg, bg = bg, fg
                px, py = self.x0 + x * cw, self.y0 + y * ch
                if bg != BG:
                    d.rectangle([px, py, px + cw + 1, py + ch], fill=bg)
                if not c.data or c.data == ' ':
                    continue
                if c.data in BLOCK_FILL:  # bars: solid, seamless rectangles
                    top, bottom, alpha = BLOCK_FILL[c.data]
                    col = tuple((a * alpha + b * (100 - alpha)) // 100 for a, b in zip(fg, bg))
                    d.rectangle([int(px), int(py + ch * top), int(px + cw) + 1, int(py + ch * bottom)],
                                fill=col)
                elif ord(c.data[0]) in PIECES:
                    d.text((px + cw / 2, py + ch / 2), c.data, font=self.pieces, fill=fg, anchor='mm')
                else:
                    font = self.fonts[c.bold] if ord(c.data[0]) in self.covered else self.fallback
                    d.text((px, py + self.baseline), c.data, font=font, fill=fg, anchor='ls')
        return img


def render(cast: str, outdir: str, width: int = 2560, height: int = 1440, fps: int = 30,
           skip: float | None = None, until: float | None = None, painter=None) -> list:
    """Write the frames and frames.txt; return [(name, start, duration)].
    `skip` defaults to the first output, `until` to the last."""
    cols, rows, events = read_cast(cast)
    if not events:
        raise SystemExit(f'{cast}: no output recorded')
    # Leaving the alternate screen at the end (tmux or htop exiting) brings
    # back the empty shell screen and tmux's "[exited]": teardown, not
    # footage, so the clip ends on the output before it.
    # tmux sometimes sends its clear in an event of its own just before.
    leave = max((j for j, (_, data) in enumerate(events) if '\x1b[?1049l' in data), default=None)
    if leave and not any('\x1b[?1049h' in data for _, data in events[leave:]):
        cut = leave
        for j in range(leave, 0, -1):
            if events[leave][0] - events[j][0] > 0.01:
                break
            if '\x1b[2J' in events[j][1]:
                cut = j
        events = events[:cut]
    painter = painter or Painter(cols, rows, width, height)
    skip = events[0][0] if skip is None else skip
    end = events[-1][0] if until is None else min(until, events[-1][0])
    screen = Screen(cols, rows)
    stream = pyte.Stream(screen)
    os.makedirs(outdir, exist_ok=True)

    frames, last, i = [], None, 0
    step = 1.0 / fps
    k = 0
    while True:
        t = skip + k * step
        if t > end:
            break
        while i < len(events) and events[i][0] <= t:
            stream.feed(events[i][1])
            i += 1
        if screen.dirty or not frames:
            screen.dirty.clear()
            snap = tuple(tuple(screen.buffer[y][x] for x in range(cols)) for y in range(rows))
            if snap != last:
                name = f'f{len(frames):06d}.png'
                painter.draw(screen).save(os.path.join(outdir, name), compress_level=1)
                frames.append([name, t - skip])
                last = snap
        k += 1
    # Output after the last tick (up to `end`) would be lost: a run shorter
    # than a frame showed only its first line (g11-parity). Draw it at `end`.
    while i < len(events) and events[i][0] <= end:
        stream.feed(events[i][1])
        i += 1
    snap = tuple(tuple(screen.buffer[y][x] for x in range(cols)) for y in range(rows))
    if snap != last:
        name = f'f{len(frames):06d}.png'
        painter.draw(screen).save(os.path.join(outdir, name), compress_level=1)
        frames.append([name, end - skip])
    out = []
    for n, (name, start) in enumerate(frames):
        stop = frames[n + 1][1] if n + 1 < len(frames) else end - skip + step
        out.append((name, start, stop - start))
    with open(os.path.join(outdir, 'frames.txt'), 'w') as f:
        for name, _, dur in out:
            f.write(f"file '{name}'\nduration {dur:.4f}\n")
        f.write(f"file '{out[-1][0]}'\n")  # the concat demuxer drops the last duration otherwise
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('cast')
    ap.add_argument('outdir')
    ap.add_argument('--width', type=int, default=2560)
    ap.add_argument('--height', type=int, default=1440)
    ap.add_argument('--fps', type=int, default=30)
    ap.add_argument('--skip', type=float, default=None, help='start here (default: the first output)')
    ap.add_argument('--until', type=float, default=None, help='stop here, in seconds of the recording')
    args = ap.parse_args()
    frames = render(args.cast, args.outdir, args.width, args.height, args.fps, args.skip, args.until)
    total = sum(d for _, _, d in frames)
    print(f'{len(frames)} frames, {total:.1f} s')
    return 0


if __name__ == '__main__':
    sys.exit(main())
