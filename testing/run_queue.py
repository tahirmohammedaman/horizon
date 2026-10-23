#!/usr/bin/env python3
"""The test queue: line up SPRTs, run workers against them, read the results.

    testing/run_queue.py add A B --nodes 20000 --note "conthist bonus"
    testing/run_queue.py add A A --option-b lmr_min_depth=64 --simplification
    testing/run_queue.py worker --concurrency 10
    testing/run_queue.py list
    testing/run_queue.py show 3
    testing/run_queue.py cancel 3

`run_sprt.py` answers one question and holds the answer in a terminal. This
holds a queue: twenty patches lined up overnight, each stopping as soon as it
has an answer, the results still there in the morning, and more than one
machine able to contribute games to the same test.

The store is a file (`--db`, default `testing/horizon.db`). Point several
workers at the same file -- on this machine, or on a shared filesystem -- and
they will divide the work without playing the same pair twice.
"""

from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from horizon_testing import cli  # noqa: E402
from horizon_testing.store import Store  # noqa: E402
from horizon_testing.worker import serve  # noqa: E402

DEFAULT_DB = Path(__file__).resolve().parent / "horizon.db"


def cmd_add(store: Store, args) -> int:
    if args.adjudicate:
        # The store has no column for it, and a flag that is accepted and
        # then ignored would put an unadjudicated result under its name.
        print("--adjudicate is not supported by the queue yet; use run_sprt.py", file=sys.stderr)
        return 2
    if args.simplification:
        elo0, elo1 = -3.0, 1.0
    else:
        elo0, elo1 = 0.0, 5.0
    if args.elo0 is not None:
        elo0 = args.elo0
    if args.elo1 is not None:
        elo1 = args.elo1

    test_id = store.create_test(
        engine_a=args.engine_a,
        engine_b=args.engine_b,
        go=cli.go_command(args),
        elo0=elo0,
        elo1=elo1,
        alpha=args.alpha,
        beta=args.beta,
        max_pairs=args.max_pairs,
        options_a=cli.parse_options(args.option_a),
        options_b=cli.parse_options(args.option_b),
        referee=args.referee or "",
        book="" if args.no_book else args.book,
        note=args.note,
        priority=args.priority,
    )

    test = store.get_test(test_id)
    print(f"queued {test.describe()}")
    print(f"  SPRT[{elo0:g}, {elo1:g}]  budget {2 * args.max_pairs} games")
    if args.note:
        print(f"  {args.note}")
    return 0


def describe_progress(store: Store, test) -> str:
    penta, illegal, crashes, endings = store.results(test.id)
    status = test.sprt.status(penta)
    elo = penta.elo()

    parts = [
        f"{penta.games:6d} games",
        f"LLR {status.llr:+6.2f}",
        f"{str(elo) if elo else 'no spread':>28}",
    ]
    if illegal or crashes:
        parts.append(f"ILLEGAL {illegal} CRASHES {crashes}")
    return "   ".join(parts)


def cmd_list(store: Store, args) -> int:
    tests = store.list_tests(state=args.state, limit=args.limit)
    if not tests:
        print("no tests")
        return 0

    for test in tests:
        marker = {"queued": " ", "running": ">", "finished": "=", "cancelled": "x"}
        print(f"{marker.get(test.state, '?')} {test.describe()}")
        print(f"    {test.state:9s} {test.verdict:14s} {describe_progress(store, test)}")
        if test.note:
            print(f"    {test.note}")

    workers = store.list_workers()
    if workers:
        print()
        for worker in workers:
            age = time.time() - worker["last_seen"]
            print(
                f"  worker {worker['id']}  {worker['concurrency']} cores"
                f"  {worker['pairs_done']} pairs  last seen {age:.0f}s ago"
            )
    return 0


def cmd_show(store: Store, args) -> int:
    test = store.get_test(args.id)
    if test is None:
        print(f"no test #{args.id}")
        return 1

    penta, illegal, crashes, endings = store.results(test.id)
    status = test.sprt.status(penta)

    print(test.describe())
    print(f"  state      {test.state}  {test.verdict}")
    print(f"  bounds     [{test.elo0:g}, {test.elo1:g}]  alpha {test.alpha} beta {test.beta}")
    print(f"  book       {test.book or '(default)'}")
    print(f"  progress   {penta.games} of {2 * test.max_pairs} games")
    print(f"  pentanomial {penta}")
    print(f"  endings    {endings}")
    print(f"  LLR        {status.llr:+.2f} in [{status.lower:.2f}, {status.upper:.2f}]")

    elo = penta.elo()
    print(f"  Elo        {elo if elo else 'no spread yet'}")

    if illegal or crashes:
        print(f"\n  ILLEGAL MOVES {illegal}   CRASHES {crashes}")
        for failure in store.failures(test.id):
            print("\n" + failure)

    return 0


def cmd_cancel(store: Store, args) -> int:
    test = store.get_test(args.id)
    if test is None:
        print(f"no test #{args.id}")
        return 1
    store.set_state(args.id, "cancelled", "cancelled by hand")
    print(f"cancelled #{args.id}")
    return 0


def cmd_worker(store: Store, args) -> int:
    print(f"worker on {store.path}, {args.concurrency} cores")

    def on_claim(test, openings) -> None:
        print(f"\n{test.describe()}")
        print(f"  claimed openings {openings.start}..{openings.stop - 1}", flush=True)

    def on_decision(test, verdict) -> None:
        print(f"  #{test.id} {verdict.upper()}   {describe_progress(store, test)}", flush=True)

    def on_pair(done, total, result) -> None:
        if done % 10 == 0 or done == total:
            print(f"    {done:4d}/{total} pairs   {result.games} games", flush=True)

    try:
        serve(
            store,
            concurrency=args.concurrency,
            poll_seconds=args.poll,
            once=args.once,
            on_claim=on_claim,
            on_pair=on_pair,
            on_decision=on_decision,
        )
    except KeyboardInterrupt:
        print("\nstopped")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--db", default=str(DEFAULT_DB))
    sub = parser.add_subparsers(dest="command", required=True)

    add = sub.add_parser("add", help="queue a test")
    cli.add_common_arguments(add)
    add.add_argument("--simplification", action="store_true", help="bounds [-3, 1]")
    add.add_argument("--elo0", type=float)
    add.add_argument("--elo1", type=float)
    add.add_argument("--alpha", type=float, default=0.05)
    add.add_argument("--beta", type=float, default=0.05)
    add.add_argument("--max-pairs", type=int, default=20000)
    add.add_argument("--note", default="", help="what this patch is")
    add.add_argument("--priority", type=int, default=0, help="higher runs first")
    add.set_defaults(func=cmd_add)

    listing = sub.add_parser("list", help="show the queue")
    listing.add_argument("--state", default="", help="queued | running | finished | cancelled")
    listing.add_argument("--limit", type=int, default=25)
    listing.set_defaults(func=cmd_list)

    show = sub.add_parser("show", help="everything about one test")
    show.add_argument("id", type=int)
    show.set_defaults(func=cmd_show)

    cancel = sub.add_parser("cancel", help="stop a test")
    cancel.add_argument("id", type=int)
    cancel.set_defaults(func=cmd_cancel)

    worker = sub.add_parser("worker", help="play games for whatever is queued")
    worker.add_argument("--concurrency", type=int, default=cli.default_concurrency())
    worker.add_argument("--poll", type=float, default=5.0, help="seconds between queue checks")
    worker.add_argument("--once", action="store_true", help="stop when the queue is empty")
    worker.set_defaults(func=cmd_worker)

    args = parser.parse_args()

    with Store(args.db) as store:
        return args.func(store, args)


if __name__ == "__main__":
    raise SystemExit(main())
