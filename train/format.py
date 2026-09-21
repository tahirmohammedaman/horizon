"""The packed training record, read from Python.

The layout is defined in `engine/include/horizon/packed.h`, and this file must
agree with it bit for bit. Everything here is vectorised over a batch of
records: decoding one record at a time in Python would make the data loader,
not the GPU, the bottleneck (SPEC 8.4).

The feature layout is also defined here, and it is the other half of the
contract with the engine -- `engine/src/eval/nnue/features.h` computes the
same index from the same piece and square, and `nnue_parity_test` is what
catches the two disagreeing.
"""

from __future__ import annotations

import numpy as np

RECORD = np.dtype(
    [
        ("occupancy", "<u8"),
        ("pieces", "u1", (16,)),
        ("score", "<i2"),
        ("result", "u1"),
        ("stm", "u1"),
        ("ply", "<u2"),
        ("rule50", "u1"),
        ("reserved", "u1"),
    ]
)
assert RECORD.itemsize == 32

BLACK_WIN, DRAW, WHITE_WIN, UNKNOWN = 0, 1, 2, 3

# 2 colours x 6 piece types x 64 squares, per perspective.
FEATURES = 768

# Padding for positions with fewer than 32 pieces: an index one past the end,
# which the model maps to a zero row.
PAD = FEATURES
MAX_PIECES = 32


def read(path: str) -> np.ndarray:
    """Memory-map a file of records. Nothing is read until it is indexed."""
    return np.memmap(path, dtype=RECORD, mode="r")


def board(records: np.ndarray) -> np.ndarray:
    """[N, 64] array of the engine's Piece codes (0 = empty).

    `pieces` holds one nibble per set bit of `occupancy`, in ascending square
    order. So the k-th occupied square takes the k-th nibble, and k is a
    running count over the occupancy bits.
    """
    occ = records["occupancy"].astype("<u8").view(np.uint8).reshape(-1, 8)
    bits = np.unpackbits(occ, axis=1, bitorder="little").astype(bool)  # [N, 64]

    raw = records["pieces"]
    nibbles = np.empty((len(records), 32), dtype=np.uint8)
    nibbles[:, 0::2] = raw & 0xF
    nibbles[:, 1::2] = raw >> 4

    k = np.cumsum(bits, axis=1) - 1
    k[~bits] = 0
    out = np.take_along_axis(nibbles, k.astype(np.int64), axis=1)
    out[~bits] = 0
    return out


def features(records: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Active feature indices from each side's perspective: two [N, 32] int64
    arrays, side to move first, padded with PAD.

    A perspective sees its own pieces as "ours" and the board from its own
    side. Black's view is the board flipped vertically (square ^ 56) with the
    colours swapped, so one weight matrix serves both sides:

        index = (colour != perspective) * 384 + (type - 1) * 64 + square'

    Decoded straight from the record rather than through `board`: the k-th
    set bit of `occupancy` *is* the k-th nibble, so one `nonzero` gives every
    piece's square and its slot at once. This is the hot loop of training
    (SPEC 8.4), and the version that built a board first and compacted it
    with a sort was nearly four times slower (0.28 s against 0.074 s per
    16k batch, measured on the Yoga).
    """
    n = len(records)
    occ = records["occupancy"].astype("<u8").view(np.uint8).reshape(-1, 8)
    bits = np.unpackbits(occ, axis=1, bitorder="little")
    rows, squares = np.nonzero(bits)  # row-major, so squares ascend within a row

    counts = bits.sum(axis=1, dtype=np.int64)
    starts = np.cumsum(counts) - counts
    k = np.arange(len(rows)) - starts[rows]  # slot of each piece in its record

    raw = records["pieces"][rows, k >> 1]
    piece = np.where(k & 1, raw >> 4, raw & 0xF).astype(np.int64)
    colour = piece >> 3
    ptype = (piece & 7) - 1

    white = (colour != 0) * 384 + ptype * 64 + squares
    black = (colour != 1) * 384 + ptype * 64 + (squares ^ 56)

    stm_black = records["stm"][rows] == 1
    stm = np.full((n, MAX_PIECES), PAD, dtype=np.int64)
    nstm = np.full((n, MAX_PIECES), PAD, dtype=np.int64)
    stm[rows, k] = np.where(stm_black, black, white)
    nstm[rows, k] = np.where(stm_black, white, black)
    return stm, nstm


def targets(records: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Score and result from the side to move's point of view.

    Returns (score_cp, result, known): result is 1 / 0.5 / 0 for a win, draw
    or loss for the side to move, and `known` is False where the record came
    from an evaluation database rather than a game.
    """
    sign = np.where(records["stm"] == 1, -1.0, 1.0)
    score = records["score"].astype(np.float32) * sign

    r = records["result"]
    known = r != UNKNOWN
    white = np.where(r == WHITE_WIN, 1.0, np.where(r == DRAW, 0.5, 0.0))
    result = np.where(sign > 0, white, 1.0 - white).astype(np.float32)
    return score.astype(np.float32), result, known


GLYPH = " PNBRQK  pnbrqk"


def fen(record) -> str:
    """Placement and side to move only -- what the network sees. Mirrors
    `unpack_fen` in the engine, minus the clocks."""
    b = board(np.asarray([record], dtype=RECORD))[0]
    rows = []
    for rank in range(7, -1, -1):
        row, empty = "", 0
        for file in range(8):
            pc = int(b[rank * 8 + file])
            if pc == 0:
                empty += 1
                continue
            if empty:
                row += str(empty)
            empty = 0
            row += GLYPH[pc]
        if empty:
            row += str(empty)
        rows.append(row)
    return "/".join(rows) + (" b" if int(record["stm"]) else " w") + " - - 0 1"
