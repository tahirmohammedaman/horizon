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
        seed: int | list[int] = 0,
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


def arrays(records: np.ndarray, lam: float) -> tuple[torch.Tensor, torch.Tensor, torch.Tensor]:
    """(stm, nstm, target) for a batch, as CPU tensors.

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

    return torch.from_numpy(stm), torch.from_numpy(nstm), torch.from_numpy(target.astype(np.float32))


def tensors(records: np.ndarray, lam: float, device: torch.device):
    """`arrays`, on `device`."""
    return tuple(t.to(device) for t in arrays(records, lam))


class Stream(torch.utils.data.IterableDataset):
    """Endless training batches, decoded in DataLoader worker processes.

    Decoding a batch costs more CPU time than the GPU takes to train on it
    (G4, batch 16384 on the G14: 27 ms against 23 ms), so it has to run
    beside the training loop, not in it. In the loop the trainer made 210k
    pos/s; three worker processes make 666k, against a GPU-only ceiling of
    728k. Three threads made 622k: numpy releases the GIL for most of the
    decode, but not all of it.

    This holds paths, not memory maps. On Windows a worker is a spawned
    process that receives the dataset pickled, and each worker opens its own
    maps when it starts iterating. Worker k draws from its own random stream,
    seeded by (seed, k).
    """

    def __init__(self, paths: list[str], batch: int, lam: float, holdout: float, seed: list[int]) -> None:
        self.paths = paths
        self.batch = batch
        self.lam = lam
        self.holdout = holdout
        self.seed = seed

    def __iter__(self) -> Iterator[tuple[torch.Tensor, torch.Tensor, torch.Tensor]]:
        info = torch.utils.data.get_worker_info()
        worker = info.id if info is not None else 0
        for records in Batches(self.paths, self.batch, self.holdout, seed=[*self.seed, worker]):
            yield arrays(records, self.lam)
