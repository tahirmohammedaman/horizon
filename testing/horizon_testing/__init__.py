"""Horizon's testing harness.

What exists today is the part M4 needed: a UCI driver, a paired-opening match
runner, and Elo with a confidence interval. The scheduler, the worker pool,
the Postgres tables and the sequential probability ratio test itself are M6.

The design rule that matters here is that **nothing in this package implements
chess rules**. Legal moves, terminal state and opening positions all come from
a referee engine process. Two independent rules implementations drift apart,
and a harness that decided game results for itself could not be trusted to
report that an engine had played an illegal move -- which is one of the things
it exists to detect.
"""

from .elo import elo_with_interval
from .engine import Engine, EngineDied, ProtocolError
from .match import MatchResult, play_match

__all__ = [
    "Engine",
    "EngineDied",
    "ProtocolError",
    "MatchResult",
    "play_match",
    "elo_with_interval",
]
