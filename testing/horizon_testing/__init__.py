"""Horizon's testing harness -- the Elo engine room.

Nothing in this package implements chess rules (D21). Legal moves, terminal
state and the opening book all come from a referee engine process. Two
independent rules implementations drift apart, and a harness that decided
chess questions for itself could not be trusted to report that an engine had
played an illegal move -- which is one of the things it exists to detect.

The layers, innermost first:

- `engine`   a synchronous UCI driver, engine-agnostic
- `match`    one opening played twice, scored as a pair
- `pool`     pairs across cores, streaming, stoppable
- `sprt`     pentanomial scoring and the sequential test
- `book`     balanced opening books, screened by the engine itself
- `store`    the queue: tests, claimed work, the pair log
- `worker`   claims pairs, plays them, decides the test
- `spsa`     the search-parameter tuner, on top of all of it
"""

from . import book, spsa, store, worker
from .engine import Analysis, Engine, EngineDied, OptionRefused, ProtocolError, Status
from .match import (
    Adjudication,
    GameRecord,
    IllegalMove,
    MatchResult,
    PairResult,
    Ply,
    play_game,
    play_match,
    play_pair,
)
from .pool import PoolConfig, iter_pairs, run_pairs
from .sprt import EloInterval, Pentanomial, Sprt, SprtStatus
from .spsa import Parameter, Schedule, Tuner, read_parameters
from .store import Store, Test

__all__ = [
    "Adjudication",
    "Analysis",
    "Engine",
    "EngineDied",
    "EloInterval",
    "GameRecord",
    "IllegalMove",
    "MatchResult",
    "OptionRefused",
    "PairResult",
    "Pentanomial",
    "Ply",
    "Parameter",
    "PoolConfig",
    "ProtocolError",
    "Schedule",
    "Sprt",
    "SprtStatus",
    "Status",
    "Store",
    "Test",
    "Tuner",
    "book",
    "read_parameters",
    "spsa",
    "store",
    "worker",
    "iter_pairs",
    "play_game",
    "play_match",
    "play_pair",
    "run_pairs",
]
