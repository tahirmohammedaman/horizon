#!/usr/bin/env python3
"""Quantise a trained network and write it as a `.hnn` file.

    train/export.py nets/gen0/last.pt nets/gen0.hnn

The layout is documented in `engine/src/eval/nnue/network.cpp`, which is the
reader and the authority; this is the only writer.
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

import numpy as np
import torch

sys.path.insert(0, str(Path(__file__).resolve().parent))

from format import FEATURES  # noqa: E402
from model import HIDDEN, QA, QB, SCALE, Gen0  # noqa: E402

VERSION = 1


def quantise(model: Gen0) -> dict[str, np.ndarray]:
    with torch.no_grad():
        ft_w = model.ft.weight[:FEATURES].cpu().double().numpy()  # [768, 512], feature-major
        ft_b = model.ft_bias.cpu().double().numpy()
        out_w = model.out.weight[0].cpu().double().numpy()  # [1024], stm half first
        out_b = model.out.bias.cpu().double().numpy()

    q = {
        "ft_w": np.round(ft_w * QA),
        "ft_b": np.round(ft_b * QA),
        "out_w": np.round(out_w * QB),
        "out_b": np.round(out_b * QA * QB),
    }

    # Refuse rather than saturate. A clipped weight would make the engine
    # disagree with the float net everywhere that weight matters, and the
    # parity test would then be measuring the clip.
    limits = {"ft_w": 32767, "ft_b": 32767, "out_w": 128, "out_b": 2**31 - 1}
    for name, arr in q.items():
        worst = float(np.abs(arr).max())
        if worst > limits[name]:
            raise ValueError(f"{name} reaches {worst:.0f}, past {limits[name]}; was the model clipped?")

    return {
        "ft_w": q["ft_w"].astype("<i2"),
        "ft_b": q["ft_b"].astype("<i2"),
        "out_w": q["out_w"].astype("<i2"),
        "out_b": q["out_b"].astype("<i4"),
    }


def integer_eval(q: dict[str, np.ndarray], stm: np.ndarray, nstm: np.ndarray) -> np.ndarray:
    """The engine's integer arithmetic, reproduced in numpy, in centipawns.

    Written independently of the C++ -- plain int64 sums rather than wrapping
    int16 vectors -- so agreement between the two is evidence, not an echo.
    The one assumption shared with the engine is that nothing overflows,
    which the weight limits in `quantise` and the clip in `model.py` ensure.
    Division truncates toward zero, as C++ integer division does.
    """
    w = np.vstack([q["ft_w"].astype(np.int64), np.zeros((1, HIDDEN), np.int64)])
    b = q["ft_b"].astype(np.int64)
    ow = q["out_w"].astype(np.int64)

    def half(idx: np.ndarray, weights: np.ndarray) -> np.ndarray:
        v = np.clip(w[idx].sum(axis=1) + b, 0, QA)
        return (v * v * weights).sum(axis=1)

    def div(a: np.ndarray, d: int) -> np.ndarray:  # C++ `/`: truncates toward zero
        return np.sign(a) * (np.abs(a) // d)

    total = half(stm, ow[:HIDDEN]) + half(nstm, ow[HIDDEN:])
    out = div(total, QA) + int(q["out_b"][0])
    return div(out * SCALE, QA * QB)


def write(model: Gen0, path: str | Path, description: str = "") -> None:
    q = quantise(model)
    desc = description.encode()
    with open(path, "wb") as f:
        f.write(b"HZNN")
        f.write(struct.pack("<8I", VERSION, FEATURES, HIDDEN, 1, QA, QB, SCALE, len(desc)))
        f.write(desc)
        f.write(q["ft_w"].tobytes())
        f.write(q["ft_b"].tobytes())
        f.write(q["out_w"].tobytes())
        f.write(q["out_b"].tobytes())


def load_checkpoint(path: str | Path) -> Gen0:
    model = Gen0()
    ck = torch.load(path, map_location="cpu")
    model.load_state_dict(ck["model"] if "model" in ck else ck)
    return model


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    model = load_checkpoint(sys.argv[1])
    write(model, sys.argv[2], description=f"exported from {sys.argv[1]}")
    print(f"wrote {sys.argv[2]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
