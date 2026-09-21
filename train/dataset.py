"""Batches from files of packed records.

SPEC 8.4: the bottleneck is decoding, not the GPU. So records are read in
large contiguous chunks from a memory map -- a random 32-byte read per record
would be a disk seek each -- and shuffled within a buffer of many chunks
drawn from random places in the data. That is not a perfect shuffle, and does
not need to be: positions within a chunk are already from many different
games, because datagen writes them thread by thread and game by game.

The last `holdout` fraction of every file is never trained on and is what
the validation loss is measured on. Split by position range, which within a
file means by game.
"""

from __future__ import annotations

from typing import Iterator

import numpy as np
import torch

import format as F

CHUNK = 1 << 16


class Batches:
    def __init__(
        self,
        paths: list[str],
        batch: int,
        holdout: float = 0.01,
        chunks_per_buffer: int = 16,
        seed: int = 0,
    ) -> None:
        self.files = [F.read(p) for p in paths]
        self.batch = batch
        self.chunks = chunks_per_buffer
        self.rng = np.random.default_rng(seed)

        self.train_len = [int(len(f) * (1.0 - holdout)) for f in self.files]
        self.valid = [f[n:] for f, n in zip(self.files, self.train_len)]
        weights = np.asarray(self.train_len, dtype=np.float64)
        if weights.sum() == 0:
            raise ValueError("no training records")
        self.weights = weights / weights.sum()

    def __len__(self) -> int:
        return sum(self.train_len)

    def _chunk(self) -> np.ndarray:
        i = self.rng.choice(len(self.files), p=self.weights)
        n = self.train_len[i]
        start = int(self.rng.integers(0, max(1, n - CHUNK)))
        return np.asarray(self.files[i][start : min(n, start + CHUNK)])

    def __iter__(self) -> Iterator[np.ndarray]:
        while True:
            buf = np.concatenate([self._chunk() for _ in range(self.chunks)])
            self.rng.shuffle(buf)
            for k in range(0, len(buf) - self.batch + 1, self.batch):
                yield buf[k : k + self.batch]

    def validation(self, limit: int = 1 << 17) -> np.ndarray:
        parts = [np.asarray(v[:limit]) for v in self.valid if len(v)]
        return np.concatenate(parts) if parts else np.empty(0, dtype=F.RECORD)


def tensors(records: np.ndarray, lam: float, device: torch.device):
    """(stm, nstm, target) for a batch.

    target = lam * sigmoid(score / 400) + (1 - lam) * result   (SPEC 8.2)

    with lam forced to 1 where the result is unknown: an evaluation database
    has no game behind each position, and a made-up result is worse than
    none.
    """
    stm, nstm = F.features(records)
    score, result, known = F.targets(records)

    wdl = 1.0 / (1.0 + np.exp(-score / 400.0))
    lam_row = np.where(known, lam, 1.0)
    target = lam_row * wdl + (1.0 - lam_row) * result

    return (
        torch.from_numpy(stm).to(device),
        torch.from_numpy(nstm).to(device),
        torch.from_numpy(target.astype(np.float32)).to(device),
    )
