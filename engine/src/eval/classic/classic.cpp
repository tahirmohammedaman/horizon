#include "horizon/eval.h"

#include "horizon/attacks.h"
#include "horizon/bitboard.h"
#include "horizon/params.h"
#include "horizon/score.h"

#include "pawns.h"
#include "psqt.h"
#include "terms.h"

namespace horizon {

namespace {

// Everything is computed from White's point of view and the sign applied once
// at the very end. Flipping per term is how sign bugs get in, and a sign bug
// in one term of an evaluation is nearly invisible -- the engine simply plays
// slightly badly in a way no assertion catches.
class Evaluation {
public:
    Evaluation(const Position& pos, const pawns::Entry& pawns) : pos_(pos), pawns_(pawns) {
        for (Color c : {WHITE, BLACK}) {
            pawnAttacks_[c] = pawn_attacks_bb(c, pos.pieces(c, PAWN));
        }
    }

    Value value() {
        Score score = piece_squares() + pawns_.score;

        for (Color c : {WHITE, BLACK}) {
            const Score side = pieces<KNIGHT>(c) + pieces<BISHOP>(c) + pieces<ROOK>(c) +
                               pieces<QUEEN>(c) + bishop_pair(c);
            score += c == WHITE ? side : -side;
        }

        return interpolate(score, phase());
    }

private:
    // The phase, counted from the pieces on the board rather than from
    // material, so that a promotion cannot push it out of range.
    int phase() const {
        return PhaseWeight[KNIGHT] * pos_.count<KNIGHT>() +  //
               PhaseWeight[BISHOP] * pos_.count<BISHOP>() +  //
               PhaseWeight[ROOK] * pos_.count<ROOK>() +      //
               PhaseWeight[QUEEN] * pos_.count<QUEEN>();
    }

    Score piece_squares() const {
        Score score;
        for (Bitboard b = pos_.pieces(); b;) {
            const Square s = pop_lsb(b);
            score += psqt::value(pos_.piece_on(s), s);
        }
        return score;
    }

    // Squares a piece of `c` may count towards its mobility: anywhere not
    // occupied by one of its own pieces and not attacked by an enemy pawn.
    //
    // Excluding pawn-attacked squares is the whole point. A queen "attacks"
    // a square a pawn covers in exactly the sense that it may never go there,
    // and counting those squares rewards pieces for pointing at a wall.
    Bitboard mobility_area(Color c) const {
        return ~(pos_.pieces(c) | pawnAttacks_[~c]);
    }

    template <PieceType Pt>
    Score pieces(Color c) {
        Score score;
        const Bitboard area = mobility_area(c);

        // Sliders see through their own queens and rooks along the relevant
        // rays: two rooks doubled on a file are each as mobile as the front
        // one, and evaluating them as if they blocked each other is wrong.
        Bitboard occupied = pos_.pieces();
        if constexpr (Pt == BISHOP || Pt == QUEEN) occupied ^= pos_.pieces(c, BISHOP, QUEEN);
        if constexpr (Pt == ROOK || Pt == QUEEN) occupied ^= pos_.pieces(c, ROOK, QUEEN);

        for (Bitboard b = pos_.pieces(c, Pt); b;) {
            const Square s = pop_lsb(b);
            const Bitboard attacks = attacks_bb<Pt>(s, occupied);
            const int reach = popcount(attacks & area);

            if constexpr (Pt == KNIGHT) score += terms::KnightMobility[reach];
            if constexpr (Pt == BISHOP) score += terms::BishopMobility[reach];
            if constexpr (Pt == ROOK) score += terms::RookMobility[reach];
            if constexpr (Pt == QUEEN) score += terms::QueenMobility[reach];

            if constexpr (Pt == ROOK) score += rook_file(c, s);
            if constexpr (Pt == KNIGHT || Pt == BISHOP) score += outpost<Pt>(c, s);
        }

        return score;
    }

    // An open file has no pawns on it at all; a semi-open file has none of
    // ours. The distinction matters because a rook behind an enemy pawn is
    // attacking something and a rook behind its own is not.
    Score rook_file(Color c, Square s) const {
        const Bitboard file = file_bb(s);

        if (!(file & pos_.pieces(c, PAWN))) {
            return file & pos_.pieces(~c, PAWN)
                       ? Score{params::rook_semi_open_file_mg, params::rook_semi_open_file_eg}
                       : Score{params::rook_open_file_mg, params::rook_open_file_eg};
        }

        return {};
    }

    // An outpost is a square a pawn cannot challenge: defended by one of our
    // pawns, and with no enemy pawn left on either adjacent file that could
    // still advance to attack it.
    template <PieceType Pt>
    Score outpost(Color c, Square s) const {
        const Rank rank = relative_rank(c, s);
        if (rank < RANK_4 || rank > RANK_6) return {};
        if (!(pawnAttacks_[c] & s)) return {};
        if (pawn_threat_zone(c, s) & pos_.pieces(~c, PAWN)) return {};

        return Pt == KNIGHT ? Score{params::knight_outpost_mg, params::knight_outpost_eg}
                            : Score{params::bishop_outpost_mg, params::bishop_outpost_eg};
    }

    // The squares an enemy pawn would have to stand on to attack `s`: the
    // adjacent files, on every rank ahead of `s` from `c`'s point of view. A
    // pawn behind it can never come back, which is what makes an outpost an
    // outpost rather than merely a nice square today.
    static Bitboard pawn_threat_zone(Color c, Square s) {
        const int r = int(rank_of(s));

        // Guarded shifts: r + 1 == 8 and r == 0 are both reachable from a
        // promotion rank, and a 64-bit shift by 64 is undefined rather than
        // zero.
        const Bitboard ahead = c == WHITE ? (r >= 7 ? 0ULL : ~0ULL << (8 * (r + 1)))
                                          : (r <= 0 ? 0ULL : (1ULL << (8 * r)) - 1);

        return adjacent_files_bb(s) & ahead;
    }

    static Bitboard adjacent_files_bb(Square s) {
        const Bitboard file = file_bb(s);
        return shift<EAST>(file) | shift<WEST>(file);
    }

    Score bishop_pair(Color c) const {
        return pos_.count<BISHOP>(c) >= 2
                   ? Score{params::bishop_pair_mg, params::bishop_pair_eg}
                   : Score{};
    }

    const Position& pos_;
    const pawns::Entry& pawns_;
    Bitboard pawnAttacks_[COLOR_NB]{};
};

// Material, untapered. Kept separate from the positional terms so that the
// tables stay centred on zero and tuning one does not move the other.
Value material(const Position& pos) {
    return pos.non_pawn_material(WHITE) - pos.non_pawn_material(BLACK) +
           PawnValue * (pos.count<PAWN>(WHITE) - pos.count<PAWN>(BLACK));
}

}  // namespace

struct ClassicEval::State {
    pawns::Table pawnTable;
};

ClassicEval::ClassicEval() : state_(std::make_unique<State>()) {}
ClassicEval::~ClassicEval() = default;
ClassicEval::ClassicEval(ClassicEval&&) noexcept = default;
ClassicEval& ClassicEval::operator=(ClassicEval&&) noexcept = default;

Value ClassicEval::evaluate(const Position& pos) const {
    const Value white = material(pos) + Evaluation(pos, state_->pawnTable.probe(pos)).value();
    const Value score = pos.side_to_move() == WHITE ? white : -white;

    return score + params::tempo;
}

}  // namespace horizon
