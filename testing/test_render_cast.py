#!/usr/bin/env python3
"""Tests for render_cast.py, the recording renderer (D47).

    python3 testing/test_render_cast.py

What matters for the video is the timing: a clip must run in real time, a
frame must last exactly as long as the terminal showed it, and a redraw
that changes nothing must not cut the clip. These run on tiny synthetic
casts with a stand-in painter, so they need pyte and Pillow but no fonts.
"""

from __future__ import annotations

import gzip
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

try:
    from PIL import Image
    import render_cast
except ImportError as e:  # pyte / Pillow live in WSL or the toolbox
    print(f'skipped: {e}')
    sys.exit(0)


class Recorder:
    """A painter that keeps what it was asked to draw."""

    def __init__(self):
        self.screens = []

    def draw(self, screen):
        self.screens.append([[screen.buffer[y][x] for x in range(screen.columns)]
                             for y in range(screen.lines)])
        return Image.new('RGB', (4, 4))


def write_cast(path: Path, events, version=3, cols=20, rows=4):
    opener = gzip.open if path.suffix == '.gz' else open
    with opener(path, 'wt', encoding='utf-8') as f:
        if version == 3:
            f.write(json.dumps({'version': 3, 'term': {'cols': cols, 'rows': rows}}) + '\n')
            last = 0.0
            for t, data in events:
                f.write(json.dumps([round(t - last, 6), 'o', data]) + '\n')
                last = t
        else:
            f.write(json.dumps({'version': 2, 'width': cols, 'height': rows}) + '\n')
            for t, data in events:
                f.write(json.dumps([t, 'o', data]) + '\n')


EVENTS = [
    (0.5, 'hello'),
    (1.0, '\x1b[H\x1b[2Jhello'),          # a redraw that changes nothing
    (1.5, '\r\n\x1b[2mdim\x1b[0m'),
    (3.0, '\x1b[H\x1b[2Jbye'),
]


class RenderTest(unittest.TestCase):
    def run_cast(self, events, name='c.cast', version=3, **kw):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / name
            write_cast(path, events, version)
            painter = Recorder()
            frames = render_cast.render(str(path), str(Path(tmp) / 'out'), fps=10, painter=painter, **kw)
            listing = (Path(tmp) / 'out' / 'frames.txt').read_text()
        return frames, painter, listing

    def test_frames_last_as_long_as_the_screen(self):
        frames, _, _ = self.run_cast(EVENTS)
        # hello (0.5 to 1.5), +dim (1.5 to 3.0), bye (3.0, one step);
        # the identical redraw at 1.0 makes no frame.
        self.assertEqual([round(s, 3) for _, s, _ in frames], [0.0, 1.0, 2.5])
        self.assertEqual([round(d, 3) for _, _, d in frames], [1.0, 1.5, 0.1])

    def test_real_time(self):
        frames, _, _ = self.run_cast(EVENTS)
        self.assertAlmostEqual(sum(d for _, _, d in frames), 3.0 - 0.5 + 0.1, places=6)

    def test_until_cuts_the_tail(self):
        frames, _, _ = self.run_cast(EVENTS, until=2.0)
        self.assertEqual(len(frames), 2)
        self.assertAlmostEqual(sum(d for _, _, d in frames), 2.0 - 0.5 + 0.1, places=6)

    def test_dim_is_kept(self):
        _, painter, _ = self.run_cast(EVENTS)
        second = painter.screens[1]
        self.assertFalse(second[0][0].blink)                  # 'h' of hello
        self.assertTrue(all(c.blink for c in second[1][:3]))  # 'dim'
        self.assertFalse(second[1][3].blink)

    def test_v2_and_gzip_read_the_same(self):
        a, _, _ = self.run_cast(EVENTS)
        b, _, _ = self.run_cast(EVENTS, name='c.cast.gz', version=2)
        self.assertEqual([(s, round(d, 6)) for _, s, d in a], [(s, round(d, 6)) for _, s, d in b])

    def test_concat_list_holds_the_last_frame(self):
        frames, _, listing = self.run_cast(EVENTS)
        lines = listing.splitlines()
        self.assertEqual(lines[-1], f"file '{frames[-1][0]}'")
        self.assertEqual(sum(1 for line in lines if line.startswith('duration')), len(frames))

    def test_output_after_the_last_tick_is_drawn(self):
        # A run shorter than a frame (g11-parity: 50 ms of test output)
        # showed only its first line before.
        frames, painter, _ = self.run_cast([(0.5, 'a'), (0.55, '\r\nb')])
        self.assertEqual([round(s, 3) for _, s, _ in frames], [0.0, 0.05])
        self.assertEqual(painter.screens[-1][1][0].data, 'b')
        self.assertAlmostEqual(sum(d for _, _, d in frames), 0.05 + 0.1, places=6)

    def test_tmux_teardown_is_not_footage(self):
        # g11-promotion-probe: both panes ended early, so tmux left the
        # alternate screen and printed [exited] before time was up.
        frames, painter, _ = self.run_cast([
            (0.5, '\x1b[?1049hsummary'),
            (0.55, '\r\nlast line'),
            (0.6, '\x1b[H\x1b[2J\x1b[?1049l'),
            (0.61, '[exited]\r\n'),
        ])
        self.assertEqual(painter.screens[-1][1][0].data, 'l')
        self.assertAlmostEqual(sum(d for _, _, d in frames), 0.05 + 0.1, places=6)
        # The clear can come in an event of its own (seen with remain-on-exit).
        _, painter, _ = self.run_cast([
            (0.5, '\x1b[?1049hsummary'),
            (0.6, '\x1b[1;20r\x1b[H\x1b[2J'),
            (0.601, '\x1b[?1049l'),
            (0.605, '[server exited]\r\n'),
        ])
        self.assertEqual(painter.screens[-1][0][0].data, 's')

    def test_tmux_status_query_does_not_crash(self):
        frames, _, _ = self.run_cast([(0.1, '\x1b[?6n\x1b[5nok')])
        self.assertEqual(len(frames), 1)


if __name__ == '__main__':
    unittest.main()
