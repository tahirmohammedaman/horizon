#!/usr/bin/env python3
"""Train a network from packed records.

    train/train.py --data data/lichess.bin --out nets/gen0 --epochs 400
    train/train.py --data data/tiny.bin --out data/scratch/net --epochs 3 \
        --batches 20 --batch 1024          # smoke test, CPU, a minute

An "epoch" here is a fixed number of batches (`--batches`), not a pass over
the data: with a hundred million positions a real pass is far longer than
the interval anyone wants between checkpoints.

AdamW, cosine decay, weights clipped after every step so the quantised net
cannot overflow (SPEC 8.4). Every epoch writes a checkpoint; the end of the
run also writes `<out>/final.hnn`.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
import time
from pathlib import Path

import numpy as np
import torch

sys.path.insert(0, str(Path(__file__).resolve().parent))

import export  # noqa: E402
from dataset import Batches, Stream, tensors  # noqa: E402
from model import Gen0  # noqa: E402


def loss_fn(out: torch.Tensor, target: torch.Tensor) -> torch.Tensor:
    # The output is in units of 400 cp, so sigmoid(out) is directly the
    # expected score the target is expressed in.
    return (torch.sigmoid(out) - target).square().mean()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", nargs="+", required=True, help="files of packed records")
    ap.add_argument("--out", required=True, help="directory for checkpoints and the net")
    ap.add_argument("--epochs", type=int, default=400)
    ap.add_argument("--batches", type=int, default=6104, help="batches per epoch (~100M positions)")
    ap.add_argument("--batch", type=int, default=16384)
    ap.add_argument("--lr", type=float, default=1e-3)
    ap.add_argument("--lr-end", type=float, default=1e-5, help="where the cosine decay ends")
    ap.add_argument("--wd", type=float, default=0.01)
    ap.add_argument("--lam", type=float, default=0.7, help="weight of the search score vs the result")
    ap.add_argument("--holdout", type=float, default=0.01)
    ap.add_argument("--device", default="cuda" if torch.cuda.is_available() else "cpu")
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--workers", type=int, default=3, help="processes decoding batches (0: the training loop decodes)")
    ap.add_argument("--resume", help="checkpoint to continue from")
    args = ap.parse_args()

    torch.manual_seed(args.seed)
    device = torch.device(args.device)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)

    data = Batches(args.data, args.batch, holdout=args.holdout, seed=args.seed)
    valid = data.validation()
    print(f"{len(data):,} training records in {len(args.data)} file(s), "
          f"{len(valid):,} held out; device {device}")

    model = Gen0().to(device)
    opt = torch.optim.AdamW(model.parameters(), lr=args.lr, weight_decay=args.wd)
    total = args.epochs * args.batches
    sched = torch.optim.lr_scheduler.LambdaLR(
        opt,
        lambda step: (args.lr_end + 0.5 * (args.lr - args.lr_end) * (1 + math.cos(math.pi * min(step, total) / total))) / args.lr,
    )

    first = 1
    if args.resume:
        ck = torch.load(args.resume, map_location=device)
        model.load_state_dict(ck["model"])
        opt.load_state_dict(ck["opt"])
        sched.load_state_dict(ck["sched"])
        first = ck["epoch"] + 1
        print(f"resumed from {args.resume} at epoch {first}")

    # The workers are seeded by the first epoch too, so a resumed run draws
    # fresh data rather than replaying the start of the run.
    loader = torch.utils.data.DataLoader(
        Stream(args.data, args.batch, args.lam, args.holdout, [args.seed, first]),
        batch_size=None,
        num_workers=args.workers,
        pin_memory=device.type == "cuda",
        persistent_workers=args.workers > 0,
    )

    config = vars(args) | {"arch": "768x512x2-1 screlu", "qa": 255, "qb": 64, "scale": 400}
    (out / "config.json").write_text(json.dumps(config, indent=2))

    def validate() -> float:
        if len(valid) == 0:
            return float("nan")
        model.eval()
        with torch.no_grad():
            losses = []
            for k in range(0, len(valid), args.batch):
                stm, nstm, y = tensors(valid[k : k + args.batch], args.lam, device)
                losses.append(loss_fn(model(stm, nstm), y).item() * len(y))
        model.train()
        return sum(losses) / len(valid)

    it = iter(loader)
    for epoch in range(first, args.epochs + 1):
        start = time.time()
        # Summed on the device: a .item() per step would make the CPU wait
        # for every step to finish before it queues the next.
        running = torch.zeros((), device=device)
        for _ in range(args.batches):
            stm, nstm, y = (t.to(device, non_blocking=True) for t in next(it))
            loss = loss_fn(model(stm, nstm), y)
            opt.zero_grad(set_to_none=True)
            loss.backward()
            opt.step()
            sched.step()
            model.clip()
            running += loss.detach()

        loss_train = running.item() / args.batches  # waits for the last step
        seconds = time.time() - start
        rate = args.batches * args.batch / seconds
        print(f"epoch {epoch:4d}  train {loss_train:.6f}  valid {validate():.6f}  "
              f"lr {sched.get_last_lr()[0]:.2e}  {rate:,.0f} pos/s", flush=True)

        # Written aside and renamed over the old one, so stopping the run
        # mid-save cannot leave it without a checkpoint to resume from.
        torch.save(
            {"model": model.state_dict(), "opt": opt.state_dict(), "sched": sched.state_dict(),
             "epoch": epoch, "config": config},
            out / "last.pt.tmp",
        )
        os.replace(out / "last.pt.tmp", out / "last.pt")

    net = out / "final.hnn"
    export.write(model, net, description=json.dumps(config))
    print(f"wrote {net}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
