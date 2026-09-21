"""The gen0 network: 768 -> 512 x 2 -> 1, SCReLU (SPEC 8.1).

Float here, int16 in the engine. The two are the same function up to
quantisation, and `dump_parity.py` plus `nnue_parity_test` are what hold them
to that. Anything that changes the arithmetic -- the activation, the order of
the two halves of the output layer, the feature layout -- has to change in
`engine/src/eval/nnue/` in the same commit.
"""

from __future__ import annotations

import torch
from torch import nn

from format import FEATURES, PAD

HIDDEN = 512

# Quantisation, matching engine/include/horizon/nnue.h.
QA = 255
QB = 64
SCALE = 400

# Weight bounds that keep the integer network exact:
#
#  - A feature-transformer weight of 1.98 quantises to 505; thirty-two of them
#    plus a bias stay inside int16, so the accumulator cannot wrap.
#  - An output weight of 1.98 quantises to 127, and 255 * 127 fits the int16
#    product the engine takes before widening (it refuses a net above 128).
FT_CLIP = 1.98
OUT_CLIP = 1.98


def screlu(x: torch.Tensor) -> torch.Tensor:
    return torch.clamp(x, 0.0, 1.0).square()


class Gen0(nn.Module):
    def __init__(self) -> None:
        super().__init__()
        # One extra row for the padding index, held at zero.
        self.ft = nn.EmbeddingBag(FEATURES + 1, HIDDEN, mode="sum", padding_idx=PAD)
        self.ft_bias = nn.Parameter(torch.zeros(HIDDEN))
        self.out = nn.Linear(2 * HIDDEN, 1)

        with torch.no_grad():
            # About thirty features are active, so this puts a fresh
            # accumulator near 0.5 -- inside SCReLU's working range rather
            # than saturated or dead.
            self.ft.weight.normal_(0.0, 0.1)
            self.ft.weight[PAD].zero_()
            self.ft_bias.fill_(0.1)
            self.out.weight.uniform_(-0.05, 0.05)
            self.out.bias.zero_()

    def forward(self, stm: torch.Tensor, nstm: torch.Tensor) -> torch.Tensor:
        """Evaluation in units of SCALE centipawns, side to move's view."""
        us = self.ft(stm) + self.ft_bias
        them = self.ft(nstm) + self.ft_bias
        return self.out(torch.cat([screlu(us), screlu(them)], dim=1)).squeeze(1)

    @torch.no_grad()
    def clip(self) -> None:
        self.ft.weight.clamp_(-FT_CLIP, FT_CLIP)
        self.ft.weight[PAD].zero_()
        self.out.weight.clamp_(-OUT_CLIP, OUT_CLIP)
