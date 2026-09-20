"""PGN formatting. Pure text; no engine needed."""

from __future__ import annotations

from horizon_server import pgn


def test_movetext_numbers_pairs():
    assert pgn.movetext(["e4", "e5", "Nf3", "Nc6"], "1-0") == "1. e4 e5 2. Nf3 Nc6 1-0"


def test_movetext_handles_an_odd_number_of_plies():
    assert pgn.movetext(["e4", "e5", "Nf3"], "*") == "1. e4 e5 2. Nf3 *"


def test_movetext_starting_with_black_uses_the_ellipsis():
    assert pgn.movetext(["e5", "Nf3"], "*", first_move_number=3, black_first=True) == (
        "3... e5 4. Nf3 *"
    )


def test_a_non_standard_start_gets_setup_headers():
    fen = "8/8/8/4k3/8/8/4P3/4K3 w - - 0 41"
    text = pgn.build(white="A", black="B", result="1-0", san=["e3"], start_fen=fen)

    assert '[SetUp "1"]' in text
    assert f'[FEN "{fen}"]' in text
    assert "41. e3 1-0" in text


def test_the_standard_start_gets_no_setup_headers():
    text = pgn.build(white="A", black="B", result="1/2-1/2", san=["e4", "e5"])
    assert "SetUp" not in text
    assert "1. e4 e5 1/2-1/2" in text


def test_long_games_wrap():
    san = ["Nf3", "Nf6"] * 40
    text = pgn.build(white="A", black="B", result="*", san=san)
    body = text.split("\n\n", 1)[1]
    assert all(len(line) <= 80 for line in body.splitlines())
