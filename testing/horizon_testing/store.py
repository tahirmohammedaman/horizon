"""The job store: queued tests, claimed work, recorded pairs.

What this is for. A single `run_sprt.py` invocation answers one question and
holds the answer in a terminal that will eventually be closed. What the next
milestone needs is a *queue* -- twenty evaluation patches lined up overnight,
each one stopping as soon as it has an answer, the results still there in the
morning, and more than one machine able to contribute games to the same test.
That is the difference between a measuring tool and testing infrastructure.

**On sqlite rather than Postgres.** The specification says Postgres, and for
the hosted server it still will be: a queue shared over a network between the
server, the Yoga and the ROG is exactly what Postgres is for. But that server
does not exist until M8, no Postgres driver builds against this machine's
Python yet, and the part that is actually hard here -- claiming work without
two workers playing the same pair, and deciding a test from results arriving
out of order -- is identical either way. So the storage is behind this one
module, the SQL is ordinary, and the Postgres implementation is a driver
swap rather than a redesign. Running it on sqlite today means the scheduler
is exercised by every test from now on instead of waiting on infrastructure.

Concurrency. Claiming is a single `UPDATE ... RETURNING` inside an immediate
transaction, so two workers can never be handed the same pair index. That is
the only operation where a race would corrupt a result rather than merely
retry, and it is worth the rest of the module being straightforward.
"""

from __future__ import annotations

import json
import os
import socket
import sqlite3
import time
from dataclasses import dataclass
from pathlib import Path

from .sprt import Pentanomial, Sprt

SCHEMA_VERSION = 1

# Ordinary SQL. The types are the ones both engines spell the same way; the
# autoincrementing key is the one line that changes for Postgres.
SCHEMA = [
    """
    CREATE TABLE IF NOT EXISTS schema_info (
        version     INTEGER NOT NULL
    )
    """,
    """
    CREATE TABLE IF NOT EXISTS commits (
        sha         TEXT PRIMARY KEY,
        message     TEXT NOT NULL DEFAULT '',
        bench_nodes INTEGER,
        created_at  REAL NOT NULL
    )
    """,
    """
    CREATE TABLE IF NOT EXISTS nets (
        name        TEXT PRIMARY KEY,
        path        TEXT NOT NULL,
        sha         TEXT NOT NULL DEFAULT '',
        note        TEXT NOT NULL DEFAULT '',
        created_at  REAL NOT NULL
    )
    """,
    """
    CREATE TABLE IF NOT EXISTS tests (
        id          INTEGER PRIMARY KEY AUTOINCREMENT,
        created_at  REAL NOT NULL,
        updated_at  REAL NOT NULL,
        state       TEXT NOT NULL,          -- queued | running | finished | cancelled
        verdict     TEXT NOT NULL DEFAULT '',
        note        TEXT NOT NULL DEFAULT '',

        engine_a    TEXT NOT NULL,
        engine_b    TEXT NOT NULL,
        options_a   TEXT NOT NULL DEFAULT '{}',
        options_b   TEXT NOT NULL DEFAULT '{}',
        referee     TEXT NOT NULL DEFAULT '',
        commit_sha  TEXT NOT NULL DEFAULT '',
        net_name    TEXT NOT NULL DEFAULT '',

        go          TEXT NOT NULL,
        book        TEXT NOT NULL DEFAULT '',
        elo0        REAL NOT NULL,
        elo1        REAL NOT NULL,
        alpha       REAL NOT NULL,
        beta        REAL NOT NULL,

        max_pairs   INTEGER NOT NULL,
        next_pair   INTEGER NOT NULL DEFAULT 0,
        priority    INTEGER NOT NULL DEFAULT 0
    )
    """,
    """
    CREATE TABLE IF NOT EXISTS pairs (
        test_id     INTEGER NOT NULL,
        opening     INTEGER NOT NULL,
        points      REAL NOT NULL,
        games       INTEGER NOT NULL,
        illegal     INTEGER NOT NULL DEFAULT 0,
        crashes     INTEGER NOT NULL DEFAULT 0,
        endings     TEXT NOT NULL DEFAULT '{}',
        failures    TEXT NOT NULL DEFAULT '',
        worker      TEXT NOT NULL DEFAULT '',
        recorded_at REAL NOT NULL,
        PRIMARY KEY (test_id, opening)
    )
    """,
    """
    CREATE TABLE IF NOT EXISTS workers (
        id          TEXT PRIMARY KEY,
        hostname    TEXT NOT NULL,
        pid         INTEGER NOT NULL,
        concurrency INTEGER NOT NULL,
        started_at  REAL NOT NULL,
        last_seen   REAL NOT NULL,
        pairs_done  INTEGER NOT NULL DEFAULT 0
    )
    """,
    "CREATE INDEX IF NOT EXISTS pairs_by_test ON pairs (test_id)",
    "CREATE INDEX IF NOT EXISTS tests_by_state ON tests (state, priority, id)",
]


@dataclass(frozen=True)
class Test:
    """A queued or running test, as the worker needs to see it."""

    id: int
    state: str
    verdict: str
    note: str
    engine_a: str
    engine_b: str
    options_a: dict[str, str]
    options_b: dict[str, str]
    referee: str
    go: str
    book: str
    elo0: float
    elo1: float
    alpha: float
    beta: float
    max_pairs: int
    next_pair: int

    @property
    def sprt(self) -> Sprt:
        return Sprt(elo0=self.elo0, elo1=self.elo1, alpha=self.alpha, beta=self.beta)

    def describe(self) -> str:
        a = self.engine_a + (f" {self.options_a}" if self.options_a else "")
        b = self.engine_b + (f" {self.options_b}" if self.options_b else "")
        return f"#{self.id} {a}  vs  {b}   '{self.go}'"


def _row_to_test(row: sqlite3.Row) -> Test:
    return Test(
        id=row["id"],
        state=row["state"],
        verdict=row["verdict"],
        note=row["note"],
        engine_a=row["engine_a"],
        engine_b=row["engine_b"],
        options_a=json.loads(row["options_a"]),
        options_b=json.loads(row["options_b"]),
        referee=row["referee"],
        go=row["go"],
        book=row["book"],
        elo0=row["elo0"],
        elo1=row["elo1"],
        alpha=row["alpha"],
        beta=row["beta"],
        max_pairs=row["max_pairs"],
        next_pair=row["next_pair"],
    )


class Store:
    def __init__(self, path: str | Path):
        self.path = str(path)
        Path(self.path).parent.mkdir(parents=True, exist_ok=True)

        self.db = sqlite3.connect(self.path, timeout=30.0, isolation_level=None)
        self.db.row_factory = sqlite3.Row
        # WAL lets a worker write results while the scheduler reads them,
        # which is the whole access pattern here.
        self.db.execute("PRAGMA journal_mode = WAL")
        self.db.execute("PRAGMA foreign_keys = ON")
        self._migrate()

    def _migrate(self) -> None:
        for statement in SCHEMA:
            self.db.execute(statement)
        if not self.db.execute("SELECT version FROM schema_info").fetchone():
            self.db.execute("INSERT INTO schema_info (version) VALUES (?)", (SCHEMA_VERSION,))

    def close(self) -> None:
        self.db.close()

    def __enter__(self) -> "Store":
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    # -- tests -------------------------------------------------------------
    def create_test(
        self,
        engine_a: str,
        engine_b: str,
        go: str,
        elo0: float = 0.0,
        elo1: float = 5.0,
        alpha: float = 0.05,
        beta: float = 0.05,
        max_pairs: int = 20000,
        options_a: dict[str, str] | None = None,
        options_b: dict[str, str] | None = None,
        referee: str = "",
        book: str = "",
        note: str = "",
        commit_sha: str = "",
        net_name: str = "",
        priority: int = 0,
    ) -> int:
        now = time.time()
        cursor = self.db.execute(
            """
            INSERT INTO tests (created_at, updated_at, state, engine_a, engine_b,
                               options_a, options_b, referee, commit_sha, net_name,
                               go, book, elo0, elo1, alpha, beta, max_pairs, note, priority)
            VALUES (?, ?, 'queued', ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            """,
            (now, now, engine_a, engine_b,
             json.dumps(options_a or {}), json.dumps(options_b or {}), referee,
             commit_sha, net_name, go, book, elo0, elo1, alpha, beta, max_pairs, note, priority),
        )
        return int(cursor.lastrowid)

    def get_test(self, test_id: int) -> Test | None:
        row = self.db.execute("SELECT * FROM tests WHERE id = ?", (test_id,)).fetchone()
        return _row_to_test(row) if row else None

    def list_tests(self, state: str = "", limit: int = 50) -> list[Test]:
        if state:
            rows = self.db.execute(
                "SELECT * FROM tests WHERE state = ? ORDER BY id DESC LIMIT ?", (state, limit)
            ).fetchall()
        else:
            rows = self.db.execute(
                "SELECT * FROM tests ORDER BY id DESC LIMIT ?", (limit,)
            ).fetchall()
        return [_row_to_test(row) for row in rows]

    def set_state(self, test_id: int, state: str, verdict: str = "") -> None:
        self.db.execute(
            "UPDATE tests SET state = ?, verdict = ?, updated_at = ? WHERE id = ?",
            (state, verdict, time.time(), test_id),
        )

    # -- claiming ----------------------------------------------------------
    def claim(self, count: int) -> tuple[Test, range] | None:
        """Take the next `count` unplayed pair indices from the front of the queue.

        The whole point of this method: the read of `next_pair` and the write
        that advances it happen in one immediate transaction, so two workers
        asking at the same moment get disjoint ranges. Everything else in
        this module can afford to be read-then-write; this cannot.
        """
        try:
            self.db.execute("BEGIN IMMEDIATE")

            row = self.db.execute(
                """
                SELECT * FROM tests
                WHERE state IN ('queued', 'running') AND next_pair < max_pairs
                ORDER BY priority DESC, id ASC
                LIMIT 1
                """
            ).fetchone()

            if row is None:
                self.db.execute("ROLLBACK")
                return None

            start = row["next_pair"]
            stop = min(start + count, row["max_pairs"])

            self.db.execute(
                "UPDATE tests SET next_pair = ?, state = 'running', updated_at = ? WHERE id = ?",
                (stop, time.time(), row["id"]),
            )
            self.db.execute("COMMIT")
        except Exception:
            self.db.execute("ROLLBACK")
            raise

        return _row_to_test(row), range(start, stop)

    def release(self, test_id: int, openings: range) -> None:
        """Hand unplayed indices back, so a stopped worker does not lose them.

        Only correct because indices are handed out in order and a test that
        has stopped will not hand out more: this rewinds `next_pair` if and
        only if nothing else has claimed past it.
        """
        self.db.execute(
            "UPDATE tests SET next_pair = ?, updated_at = ? WHERE id = ? AND next_pair = ?",
            (openings.start, time.time(), test_id, openings.stop),
        )

    # -- results -----------------------------------------------------------
    def record_pair(
        self,
        test_id: int,
        opening: int,
        points: float,
        games: int,
        illegal: int = 0,
        crashes: int = 0,
        endings: dict[str, int] | None = None,
        failures: str = "",
        worker: str = "",
    ) -> None:
        # A pair index is claimed by exactly one worker, so a conflict here
        # means a bug in claiming rather than a retry -- but a replayed
        # result should not double-count either, hence the REPLACE.
        self.db.execute(
            """
            INSERT OR REPLACE INTO pairs
                (test_id, opening, points, games, illegal, crashes, endings,
                 failures, worker, recorded_at)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            """,
            (test_id, opening, points, games, illegal, crashes,
             json.dumps(endings or {}), failures, worker, time.time()),
        )

    def results(self, test_id: int) -> tuple[Pentanomial, int, int, dict[str, int]]:
        """Everything recorded for a test, recomputed from the pair log.

        Recomputed rather than accumulated in a counter column on purpose:
        with several workers writing, a counter is a lost update waiting to
        happen, and the pair log is small enough that a sum over it costs
        nothing worth saving.
        """
        penta = Pentanomial()
        illegal = crashes = 0
        endings: dict[str, int] = {}

        for row in self.db.execute(
            "SELECT points, games, illegal, crashes, endings FROM pairs WHERE test_id = ?",
            (test_id,),
        ):
            illegal += row["illegal"]
            crashes += row["crashes"]
            for key, value in json.loads(row["endings"]).items():
                endings[key] = endings.get(key, 0) + value
            if row["games"] == 2 and not row["illegal"] and not row["crashes"]:
                penta.add(row["points"])

        return penta, illegal, crashes, endings

    def failures(self, test_id: int, limit: int = 5) -> list[str]:
        rows = self.db.execute(
            "SELECT failures FROM pairs WHERE test_id = ? AND failures != '' LIMIT ?",
            (test_id, limit),
        ).fetchall()
        return [row["failures"] for row in rows]

    # -- workers -----------------------------------------------------------
    def register_worker(self, concurrency: int) -> str:
        worker_id = f"{socket.gethostname()}:{os.getpid()}"
        now = time.time()
        self.db.execute(
            """
            INSERT OR REPLACE INTO workers
                (id, hostname, pid, concurrency, started_at, last_seen, pairs_done)
            VALUES (?, ?, ?, ?, ?, ?, COALESCE((SELECT pairs_done FROM workers WHERE id = ?), 0))
            """,
            (worker_id, socket.gethostname(), os.getpid(), concurrency, now, now, worker_id),
        )
        return worker_id

    def heartbeat(self, worker_id: str, pairs_done: int = 0) -> None:
        self.db.execute(
            "UPDATE workers SET last_seen = ?, pairs_done = pairs_done + ? WHERE id = ?",
            (time.time(), pairs_done, worker_id),
        )

    def list_workers(self, stale_after: float = 120.0) -> list[sqlite3.Row]:
        cutoff = time.time() - stale_after
        return self.db.execute(
            "SELECT * FROM workers WHERE last_seen >= ? ORDER BY id", (cutoff,)
        ).fetchall()

    # -- provenance --------------------------------------------------------
    def record_commit(self, sha: str, message: str = "", bench_nodes: int | None = None) -> None:
        self.db.execute(
            "INSERT OR REPLACE INTO commits (sha, message, bench_nodes, created_at) "
            "VALUES (?, ?, ?, ?)",
            (sha, message, bench_nodes, time.time()),
        )

    def record_net(self, name: str, path: str, sha: str = "", note: str = "") -> None:
        self.db.execute(
            "INSERT OR REPLACE INTO nets (name, path, sha, note, created_at) VALUES (?, ?, ?, ?, ?)",
            (name, path, sha, note, time.time()),
        )
