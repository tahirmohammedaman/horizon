#!/usr/bin/env python3
"""Tests for the viewers' replay parsing: watch_train.timeline, watch_gpu.

    python3 train/test_watchers.py

A replay for the video (D47) must put each line of a real log at a time
the log supports, and read the recorded numbers back exactly; these check
that on the archived gen0 files in docs/results/raw/.
"""

from __future__ import annotations

import sys
import unittest
from datetime import datetime
from pathlib import Path

HERE = Path(__file__).resolve().parent
RAW = HERE.parent / "docs" / "results" / "raw"
sys.path.insert(0, str(HERE))

import watch_gpu  # noqa: E402
import watch_train  # noqa: E402

LOG = """\
== 2026-10-22T15:53:34 start: python -u train\\train.py --epochs 4
239,612,974 training records in 1 file(s), 131,072 held out; device cuda
epoch    1  train 0.007707  valid 0.004924  lr 1.00e-03  736,653 pos/s
epoch    2  train 0.006539  valid 0.004863  lr 1.00e-03  705,507 pos/s
== 2026-10-22T15:58:34 stopped by gen0.ps1
== 2026-10-22T16:00:00 start: python -u train\\train.py --epochs 4 --resume x
epoch    3  train 0.006312  valid 0.004762  lr 1.00e-03  703,279 pos/s
epoch    4  train 0.006312  valid 0.004762  lr 1.00e-03  703,279 pos/s
wrote nets\\gen0\\final.hnn
== 2026-10-22T16:10:00 exit 0
"""


class TimelineTest(unittest.TestCase):
    def test_epochs_spread_evenly_between_stamps(self):
        t = watch_train.timeline(LOG)
        when = {line.split()[1]: at for at, line in t if line.startswith("epoch")}
        self.assertEqual(when["1"], datetime(2026, 10, 22, 15, 56, 4))
        self.assertEqual(when["2"], datetime(2026, 10, 22, 15, 58, 34))
        self.assertEqual(when["3"], datetime(2026, 10, 22, 16, 5, 0))
        self.assertEqual(when["4"], datetime(2026, 10, 22, 16, 10, 0))

    def test_other_lines_take_the_time_before(self):
        t = dict((line, at) for at, line in watch_train.timeline(LOG))
        self.assertEqual(t["239,612,974 training records in 1 file(s), 131,072 held out; device cuda"],
                         datetime(2026, 10, 22, 15, 53, 34))
        self.assertEqual(t["wrote nets\\gen0\\final.hnn"], datetime(2026, 10, 22, 16, 10, 0))

    def test_order_and_count_kept(self):
        t = watch_train.timeline(LOG)
        self.assertEqual([line for _, line in t], LOG.splitlines())
        self.assertEqual([at for at, _ in t], sorted(at for at, _ in t))

    def test_gen0_log(self):
        path = RAW / "g5-gen0-train.log"
        if not path.exists():
            self.skipTest("no archived gen0 log")
        t = watch_train.timeline(path.read_text(encoding="utf-8"))
        run = watch_train.parse("\n".join(line for _, line in t))
        self.assertEqual(run.last.number, 200)
        self.assertEqual(run.state, "finished")
        self.assertEqual([at for at, _ in t], sorted(at for at, _ in t))


class GpuTest(unittest.TestCase):
    def test_samples(self):
        rows = watch_gpu.samples("timestamp, utilization.gpu [%], memory.used [MiB], power.draw [W]\n"
                                 "2026/10/22 15:03:26.653, 35 %, 561 MiB, 29.72 W\n")
        self.assertEqual(rows, [(datetime(2026, 10, 22, 15, 3, 26, 653000), 35, 561, 29.72)])

    def test_g4_files(self):
        csv, log = RAW / "g4-probe-gpu-before.csv", RAW / "g4-probe-workers.log"
        if not (csv.exists() and log.exists()):
            self.skipTest("no archived G4 probe")
        rows = watch_gpu.samples(csv.read_text(encoding="utf-8"))
        self.assertEqual(len(rows), 27)
        self.assertEqual(max(r[1] for r in rows), 53)
        sweep = watch_gpu.sweep(log.read_text(encoding="utf-8"))
        self.assertEqual([r[0] for r in sweep], [0, 1, 2, 3, 4, 6])
        self.assertEqual(sweep[0], (0, 37, 318964.0))
        self.assertEqual(sweep[3], (3, 69, 665718.0))


if __name__ == "__main__":
    unittest.main()
