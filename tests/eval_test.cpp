// The handcrafted evaluation.
//
// An evaluation is the hardest part of an engine to test, because almost
// nothing about it is *wrong* in a way an assertion can name -- a term that
// is worth 12 when it should be worth 30 produces an engine that plays a
// little worse, and no test will ever say so. That is what the SPRT harness
// is for.
//
// What can be tested is the structure around the terms, and the structure is
// where the bugs that cost whole games live: a table read upside down, a sign
// applied twice, a phase that walks outside its range. The central test here
// is mirror symmetry, and it earns its place -- of the ways to get a
// piece-square table wrong, nearly all of them break it.

#include "horizon/eval.h"

#include <doctest/doctest.h>

#include <cctype>
#include <string>
#include <vector>

#include "horizon/params.h"
#include "horizon/position.h"
#include "horizon/score.h"

#include "pawns.h"
#include "psqt.h"
#include "terms.h"

using namespace horizon;

namespace {

Value eval_of(const std::string& fen) {
    Position pos(fen);
    ClassicEval eval;
    return eval.evaluate(pos);
}

// Flip a FEN about the middle of the board and swap the colours, textually.
//
// Done on the string rather than with the engine's own square mirroring on
// purpose: a test that mirrors a position using the same `relative_square`
// the evaluation uses would agree with the evaluation about which way up the
// board is even when both are wrong.
std::string mirror(const std::string& fen) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= fen.size(); ++i) {
        if (i == fen.size() || fen[i] == ' ') {
            if (i > start) fields.push_back(fen.substr(start, i - start));
            start = i + 1;
        }
    }
    REQUIRE(fields.size() >= 4);

    const auto swap_case = [](char c) {
        return char(std::islower(c) ? std::toupper(c) : std::tolower(c));
    };

    // Ranks are listed 8 to 1, so reversing the rank list flips the board.
    std::vector<std::string> ranks;
    start = 0;
    for (std::size_t i = 0; i <= fields[0].size(); ++i) {
        if (i == fields[0].size() || fields[0][i] == '/') {
            ranks.push_back(fields[0].substr(start, i - start));
            start = i + 1;
        }
    }

    std::string board;
    for (auto it = ranks.rbegin(); it != ranks.rend(); ++it) {
        if (!board.empty()) board += '/';
        for (char c : *it) board += swap_case(c);
    }

    const std::string side = fields[1] == "w" ? "b" : "w";

    // Castling rights swap colour, and then have to be put back into the
    // canonical KQkq order -- "kqKQ" describes the same position, but a FEN
    // that round-trips is worth more than one that merely parses.
    std::string castling;
    if (fields[2] != "-") {
        for (char want : std::string("KQkq")) {
            if (fields[2].find(swap_case(want)) != std::string::npos) castling += want;
        }
    }
    if (castling.empty()) castling = "-";

    // An en passant square flips rank with everything else: only ranks 3 and
    // 6 can ever hold one.
    std::string ep = fields[3];
    if (ep != "-" && ep.size() == 2) ep[1] = ep[1] == '3' ? '6' : '3';

    std::string out = board + " " + side + " " + castling + " " + ep;
    for (std::size_t i = 4; i < fields.size(); ++i) out += " " + fields[i];
    return out;
}

void check_symmetric(const char* fen) {
    CAPTURE(std::string(fen));
    const std::string other = mirror(fen);
    CAPTURE(other);

    // Both are read from the side to move's point of view, and the mirrored
    // position is the same position with the players swapped -- so the same
    // player is on move in both, looking at the same thing.
    CHECK(eval_of(fen) == eval_of(other));
}

const char* Positions[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 4 4",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "8/8/8/4k3/8/3K4/8/8 w - - 0 1",
    "4k3/8/8/8/8/8/4P3/4K3 w - - 0 1",
    "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1",
    "8/5k2/8/8/8/8/2Q5/4K3 b - - 0 1",
    "rnb1kbnr/pp1ppppp/8/q1p5/8/2N5/PPPPPPPP/R1BQKBNR w KQkq - 2 3",

    // Pawn structure specifically: doubled and isolated, a passed pawn, a
    // backward pawn, and a chain. Every one of these terms is a place to
    // apply a sign to the wrong colour.
    "4k3/pp4pp/8/8/8/8/PPP3P1/4K3 w - - 0 1",
    "4k3/8/8/3P4/8/8/8/4K3 w - - 0 1",
    "4k3/1p6/8/1P6/8/8/8/4K3 w - - 0 1",
    "4k3/p1p2p1p/8/8/8/8/PP4PP/4K3 b - - 0 1",
    "4k3/2p5/1p6/p7/8/8/PPP5/4K3 w - - 0 1",

    // King safety: a castled king with an intact shelter, one whose shelter
    // has been pushed, one on an open file, and one with enemy pieces aimed
    // at its zone. The rank-8 shift that this term got wrong was undefined
    // behaviour reachable from the starting position, so the whole family is
    // here.
    "r1bq1rk1/pppp1ppp/2n2n2/2b1p3/2B1P3/2NP1N2/PPP2PPP/R1BQ1RK1 w - - 0 1",
    "r1bq1rk1/pp3ppp/2n2n2/2bpp3/8/2NP1NP1/PPP2P1P/R1BQ1RK1 b - - 0 1",
    "r4rk1/ppp2ppp/8/8/8/8/PPP2PPP/R4RK1 w - - 0 1",
    "6k1/5ppp/8/8/1q6/8/5PPP/6K1 w - - 0 1",
    "3qk3/8/8/8/8/8/8/3QK3 w - - 0 1",
};

}  // namespace

TEST_CASE("eval - the mirror helper actually mirrors") {
    // Without this, the symmetry test below would pass just as happily if
    // `mirror` returned its argument -- which is the most likely way for it
    // to be wrong, and would silently retire the most valuable test here.
    const std::string fen = "r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 4 4";
    const std::string flipped = mirror(fen);

    CHECK(flipped != fen);
    CHECK(flipped == "rnbqk2r/pppp1ppp/5n2/2b1p3/4P3/2N5/PPPP1PPP/R1BQKBNR w KQkq - 4 4");
    CHECK(mirror(flipped) == fen);
}

TEST_CASE("eval - a mirrored position evaluates identically") {
    // The single most valuable evaluation test. A piece-square table read
    // upside down, a black table that was not negated, a term measured from
    // the wrong colour's point of view -- all of them break this and almost
    // nothing else catches any of them.
    for (const char* fen : Positions) {
        check_symmetric(fen);
    }
}

TEST_CASE("eval - the starting position is level") {
    // Whatever the tables say, they must say it symmetrically. The only
    // thing left is the tempo bonus, which is the side to move's by
    // definition.
    Position pos("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    ClassicEval eval;
    CHECK(eval.evaluate(pos) == params::tempo);
}

TEST_CASE("eval - material dominates position") {
    // A piece is worth more than any arrangement of pieces. If a positional
    // term ever outweighs a knight, it is a bug in the term's scale, and the
    // search will happily give away material to collect it.
    const Value queen_down =
        eval_of("rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    CHECK(queen_down > 800);

    const Value piece_up = eval_of("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKB1R b KQkq - 0 1");
    CHECK(piece_up > 250);
}

TEST_CASE("eval - the king wants different squares in each phase") {
    // The clearest case for tapering there is, and the one term where the two
    // halves of the score genuinely disagree rather than merely differ in
    // size.
    //
    // Asserted on the table rather than on two positions. Moving a king
    // changes what every other piece can reach, so a whole-position
    // comparison measures mobility at least as much as it measures the king's
    // square -- which is how the first version of this test came to pass for
    // the wrong reason and then fail when mobility was added.
    const Score tucked = psqt::value(W_KING, SQ_G1);
    const Score central = psqt::value(W_KING, SQ_E4);

    CHECK(tucked.mg > central.mg);  // behind the pawns while the queens are on
    CHECK(central.eg > tucked.eg);  // in the middle once they are off

    // And the same for Black, mirrored, since that flip is generated rather
    // than written out.
    CHECK(psqt::value(B_KING, SQ_G8) == -tucked);
    CHECK(psqt::value(B_KING, SQ_E5) == -central);
}

TEST_CASE("eval - mobility curves are monotone and start negative") {
    // A piece with nowhere to go is a liability, not merely unhelpful. If any
    // of these curves started at zero the evaluation would never prefer
    // freeing a trapped piece to any other quiet move of equal value.
    //
    // That was true of the hand-authored v1 table by construction. Once
    // Texel fits these curves from game outcomes (D37), shape is no longer
    // something the fit is asked to preserve -- only playing strength is,
    // and an SPRT already judged this table on that basis (D38). Downgraded
    // to WARN: still visible if a curve looks strange, no longer a reason to
    // reject a table a real match already accepted.
    const auto check_curve = [](const Score* curve, int size, const char* name) {
        CAPTURE(std::string(name));
        WARN(curve[0].mg < 0);
        WARN(curve[0].eg < 0);
        WARN(curve[size - 1].mg > 0);
        WARN(curve[size - 1].eg > 0);

        for (int i = 1; i < size; ++i) {
            CAPTURE(i);
            WARN(curve[i].mg >= curve[i - 1].mg);
            WARN(curve[i].eg >= curve[i - 1].eg);
        }
    };

    check_curve(terms::KnightMobility, 9, "knight");
    check_curve(terms::BishopMobility, 14, "bishop");
    check_curve(terms::RookMobility, 15, "rook");
    check_curve(terms::QueenMobility, 28, "queen");
}

TEST_CASE("eval - a mobility curve is never indexed past its end") {
    // The index is a popcount of reachable squares, so the bound is a fact
    // about the board rather than about the table -- but it is a fact the
    // table's size depends on, and a queen on an empty board is one square
    // from the end of its curve.
    // Queen on d5 with an empty board reaches exactly 27 squares, which is
    // the last entry of a 28-entry curve.
    Position pos("8/7k/8/3Q4/8/8/8/K7 w - - 0 1");
    ClassicEval eval;

    // Does not crash, and the queen is doing well.
    CHECK(eval.evaluate(pos) > 800);
}

TEST_CASE("eval - the pawn table returns what the computation would have") {
    // A cache is only as good as the claim that it returns the same answer.
    // This one is keyed on a hash, so the failure mode is not "slightly
    // stale" -- it is a different position's pawn structure, scored with full
    // confidence, for as long as that key stays in the table.
    const char* fens[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "4k3/pp4pp/8/8/8/8/PPP3P1/4K3 w - - 0 1",
        "4k3/8/8/3P4/8/8/8/4K3 w - - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    };

    pawns::Table table;

    for (const char* fen : fens) {
        CAPTURE(std::string(fen));
        Position pos(fen);

        // What the table says, on a miss and then on a hit.
        const pawns::Entry miss = table.probe(pos);
        const pawns::Entry hit = table.probe(pos);

        // What it would have been without a table at all.
        pawns::Entry fresh{};
        fresh.score =
            pawns::evaluate_side(pos, WHITE, fresh) - pawns::evaluate_side(pos, BLACK, fresh);

        CHECK(miss.score == fresh.score);
        CHECK(hit.score == fresh.score);
        CHECK(hit.passed[WHITE] == fresh.passed[WHITE]);
        CHECK(hit.passed[BLACK] == fresh.passed[BLACK]);
    }
}

TEST_CASE("eval - the same pawns score the same behind different pieces") {
    // The property the table depends on, stated directly: the pawn score is a
    // function of the pawns. If any term here reached for a piece, the cache
    // would be returning an answer computed for a different position -- and
    // the position it was computed for would be one the search had already
    // moved on from.
    pawns::Table table;

    Position a("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    Position b("1nbqkbn1/pppppppp/8/8/8/8/PPPPPPPP/1NBQKBN1 w - - 0 1");

    REQUIRE(a.pawn_key() == b.pawn_key());
    CHECK(table.probe(a).score == table.probe(b).score);
}

TEST_CASE("eval - passed pawns are found and are worth more further up") {
    pawns::Table table;

    // A white pawn on d5 with no black pawn able to stop it.
    Position near("4k3/8/8/3P4/8/8/8/4K3 w - - 0 1");
    CHECK(table.probe(near).passed[WHITE] == square_bb(SQ_D5));
    CHECK(table.probe(near).passed[BLACK] == 0);

    // The same pawn two ranks further on is worth more, in both phases.
    // Black king off the promotion diagonal, or the pawn would be giving check.
    Position far("7k/3P4/8/8/8/8/8/4K3 w - - 0 1");
    CHECK(table.probe(far).passed[WHITE] == square_bb(SQ_D7));
    CHECK(table.probe(far).score.eg > table.probe(near).score.eg);

    // Blocked by an enemy pawn in front, it is not passed at all.
    Position blocked("4k3/8/3p4/3P4/8/8/8/4K3 w - - 0 1");
    CHECK(table.probe(blocked).passed[WHITE] == 0);

    // Nor when an enemy pawn on an adjacent file can still challenge it.
    Position challenged("4k3/8/2p5/3P4/8/8/8/4K3 w - - 0 1");
    CHECK(table.probe(challenged).passed[WHITE] == 0);

    // But one that is already past that pawn is passed.
    Position beyond("4k3/8/8/3P4/2p5/8/8/4K3 w - - 0 1");
    CHECK(table.probe(beyond).passed[WHITE] == square_bb(SQ_D5));
}

TEST_CASE("eval - the classic pawn weaknesses cost something") {
    const auto white_score = [](const char* fen) {
        Position pos(fen);
        pawns::Table table;
        return table.probe(pos).score;
    };

    // Three pawns abreast, against the same three with one doubled and the
    // file beside it empty. Same material, worse structure.
    const Score healthy = white_score("4k3/8/8/8/8/8/PPP5/4K3 w - - 0 1");
    const Score doubled = white_score("4k3/8/8/8/8/P7/P1P5/4K3 w - - 0 1");
    CHECK(doubled.mg < healthy.mg);

    // An isolated pawn, with no friendly pawn on either neighbouring file.
    const Score isolated = white_score("4k3/8/8/8/8/8/P1P5/4K3 w - - 0 1");
    const Score connected = white_score("4k3/8/8/8/8/8/PP6/4K3 w - - 0 1");
    CHECK(isolated.eg < connected.eg);
}

TEST_CASE("eval - shelter and storm apply only in the middlegame") {
    // Asserted on the tables. Trying to show this by comparing two positions
    // means moving either the king or the pawns, and moving the pawns changes
    // their structure and their piece-square values by far more than the
    // shelter term is worth -- which is how the first version of this test
    // came to compare 1010 against 1014 and call it a shelter measurement.
    for (int r = 0; r < RANK_NB; ++r) {
        CAPTURE(r);
        CHECK(terms::Shelter[r].eg == 0);
        CHECK(terms::Storm[r].eg == 0);
    }

    // With the queens off there is nothing to be sheltered from, and a king
    // that stays home in an endgame is losing it. That is the whole reason
    // the endgame column is zero rather than small.
    // Index 1 is a pawn on its own second rank, which is the shelter a
    // castled king actually has. Getting this off by one gave that case a
    // score of zero -- the commonest position on the board, silently not
    // counted.
    //
    // The sign and ordering claims below are about fitted numbers, not a
    // structural fact -- unlike the .eg == 0 checks above -- so they are
    // WARN: worth seeing after a refit, not a reason to block one (D38).
    WARN(terms::Shelter[1].mg > 0);
    WARN(terms::Shelter[0].mg < 0);                     // no pawn on the file at all is worst
    WARN(terms::Shelter[1].mg > terms::Shelter[4].mg);  // closer is better

    // A storm pawn is dangerous while it can still meet our shelter pawns
    // and open a file -- ranks 3 and 4 from our side. One that has already
    // reached our second rank got past them: it opens nothing, it is
    // usually blockaded by the king itself, and it is a target. The v1
    // table scored it as the worst case; two independent Texel fits both
    // put it at +190, and the fitted value beat the hand one head to head
    // (D39). This is the shape that was measured, not the one assumed.
    WARN(terms::Storm[3].mg < 0);
    WARN(terms::Storm[4].mg < 0);
    WARN(terms::Storm[1].mg > terms::Storm[3].mg);
}

TEST_CASE("eval - a king in the middlegame belongs behind its pawns") {
    const auto score = [](const char* fen) {
        Position pos(fen);
        ClassicEval eval;
        return eval.evaluate(pos);
    };

    // Same material and the same pawns; only the king has moved. Both the
    // king's own table and the shelter term say the same thing here, and the
    // test claims only what they agree on.
    //
    // It has to actually be a middlegame. The first version had two queens
    // and nothing else, which is phase 8 of 24 -- mostly endgame, where a
    // centralised king is *right* -- and it began failing once the king
    // tables were fitted. D38 blamed Storm[1]; there is not a black pawn on
    // the board. With rooks and knights on, every build since the first
    // king table agrees by well over a hundred centipawns.
    const Value behind = score("rn1qk1nr/8/8/8/8/8/5PPP/RN1Q1RKN w - - 0 1");
    const Value exposed = score("rn1qk1nr/8/8/3K4/8/8/5PPP/RN1Q1R1N w - - 0 1");
    CHECK(behind > exposed);
}

TEST_CASE("eval - one attacker is not an attack") {
    // A single piece looking at a king zone is a developing move. If it
    // scored as danger, the evaluation would pay to keep pieces at home --
    // and every opening move that pointed a bishop at a king would look like
    // a threat.
    Position lone("3qk3/8/8/8/8/5b2/5PPP/3Q2K1 w - - 0 1");
    Position pair("3qk3/8/8/8/8/5bn1/5PPP/3Q2K1 w - - 0 1");

    ClassicEval eval;

    // The second position hands Black an extra knight, so compare against
    // the same material rather than against the first position directly.
    Position lone_plus_knight("3qk3/8/8/8/8/5b1n/5PPP/3Q2K1 w - - 0 1");

    const Value spread = eval.evaluate(lone_plus_knight);
    const Value focused = eval.evaluate(pair);

    // Same material, same king, one knight moved from h3 to g3 where it
    // joins the attack. Focused must be worse for White.
    CHECK(focused < spread);
    CHECK(eval.evaluate(lone) > focused);
}

TEST_CASE("eval - a threatened piece costs its owner") {
    // The same pawn one square apart: on e4 it attacks the knight on d5,
    // which nothing defends; on e3 it attacks nothing. The difference is a
    // pawn threat and a hanging piece, less whatever the pawn's own square
    // is worth -- which is small next to both.
    const Value threat = eval_of("4k3/8/8/3n4/4P3/8/8/4K3 w - - 0 1");
    const Value quiet = eval_of("4k3/8/8/3n4/8/4P3/8/4K3 w - - 0 1");
    CHECK(threat - quiet > (params::threat_by_pawn_eg + params::threat_hanging_eg) / 2);

    // And it is the attacker's: with colours swapped, the sign goes with them.
    CHECK(eval_of(mirror("4k3/8/8/3n4/4P3/8/8/4K3 w - - 0 1")) == threat);
}

TEST_CASE("eval - phase runs from all pieces to bare kings") {
    // Out-of-range phases are the kind of thing that only happens in a real
    // game, in an endgame nobody was looking at, after a promotion.
    CHECK(interpolate(Score{100, 200}, PHASE_MIDGAME) == 100);
    CHECK(interpolate(Score{100, 200}, 0) == 200);
    CHECK(interpolate(Score{100, 200}, PHASE_MIDGAME / 2) == 150);

    // Three queens a side is legal. Clamping, not extrapolating.
    CHECK(interpolate(Score{100, 200}, 99) == 100);
    CHECK(interpolate(Score{100, 200}, -5) == 200);
}

TEST_CASE("eval - promotion beyond the initial material does not break the phase") {
    // Nine queens is a legal position and the search will reach odder ones.
    const Value score = eval_of("QQQQQQQQ/QQQQQQQk/8/8/8/8/8/K7 b - - 0 1");
    CHECK(score < -1000);
    check_symmetric("QQQQQQQQ/QQQQQQQk/8/8/8/8/8/K7 b - - 0 1");
}
