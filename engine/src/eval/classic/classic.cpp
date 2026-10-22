#include <algorithm>

#include "horizon/attacks.h"
#include "horizon/bitboard.h"
#include "horizon/eval.h"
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

            // The king's zone: the squares it stands on and beside, plus the
            // rank in front of it. An attack on the square a king could step
            // to is an attack on the king, which is why the zone is bigger
            // than the king's own square.
            const Square king = pos.square<KING>(c);
            const Bitboard around = attacks_bb<KING>(king) | king;
            kingZone_[c] = around | (c == WHITE ? shift<NORTH>(around) : shift<SOUTH>(around));
            kingAttacks_[c] = around;
            attacked_[c] = pawnAttacks_[c] | attacks_bb<KING>(king);
        }
    }

    Value value() {
        Score score = piece_squares() + pawns_.score;

        // The piece loop has to run for both colours before king safety can,
        // because king safety is a question about what the *other* side's
        // pieces reach -- and that is counted as a side effect of walking
        // them for mobility rather than by walking them twice.
        for (Color c : {WHITE, BLACK}) {
            const Score side = pieces<KNIGHT>(c) + pieces<BISHOP>(c) + pieces<ROOK>(c) +
                               pieces<QUEEN>(c) + bishop_pair(c);
            score += c == WHITE ? side : -side;
        }

        score += king_safety(WHITE) - king_safety(BLACK);
        score += threats(WHITE) - threats(BLACK);
        score += passed(WHITE) - passed(BLACK);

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
    Bitboard mobility_area(Color c) const { return ~(pos_.pieces(c) | pawnAttacks_[~c]); }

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

            attacked_[c] |= attacks;
            if constexpr (Pt == KNIGHT || Pt == BISHOP) attackedByMinor_[c] |= attacks;
            if constexpr (Pt == ROOK) attackedByRook_[c] |= attacks;

            // Note the attack on the enemy king's zone while we are here.
            if (const Bitboard zone = attacks & kingZone_[~c]) {
                ++kingAttackers_[c];
                kingAttackWeight_[c] += terms::KingAttackWeight[Pt];
                kingZoneAttacks_[c] += popcount(zone & kingAttacks_[~c]);
            }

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

    // What `c`'s king has to fear. Returned as a score for `c`, so it is
    // negative when the king is in trouble.
    Score king_safety(Color c) const {
        const Color them = ~c;

        Score score = shelter(c);

        // One piece looking at a king zone is a developing move, not an
        // attack. Counting it makes the evaluation nervous about nothing and
        // -- worse -- makes it pay to keep pieces at home.
        if (kingAttackers_[them] < params::king_danger_min_attackers) return score;

        // Squared, because two attackers are far more than twice one: an
        // attack that cannot be answered piece for piece is what a king
        // actually loses to.
        const int units =
            kingAttackWeight_[them] + params::king_zone_weakness * kingZoneAttacks_[them];

        int danger = units * units / params::king_danger_divisor;
        danger = std::min(danger, int(params::king_danger_max));

        // Middlegame only. With the queens gone there is nothing left to be
        // afraid of, and a king that hides in an endgame is losing it.
        score += Score{-danger, 0};
        return score;
    }

    // What `c` threatens: enemy pieces attacked by something cheaper, and
    // enemy pieces attacked and not defended at all. Needs every piece of
    // both colours walked first, like king safety, because "defended" is a
    // question about the other side's attacks.
    Score threats(Color c) const {
        const Color them = ~c;
        const Bitboard targets = pos_.pieces(them) & ~pos_.pieces(them, PAWN, KING);
        const Bitboard heavy = pos_.pieces(them, ROOK, QUEEN);

        const int byPawn = popcount(targets & pawnAttacks_[c]);
        const int byMinor = popcount(heavy & attackedByMinor_[c]);
        const int byRook = popcount(pos_.pieces(them, QUEEN) & attackedByRook_[c]);
        const int hanging = popcount(targets & attacked_[c] & ~attacked_[them]);

        return Score{params::threat_by_pawn_mg, params::threat_by_pawn_eg} * byPawn +
               Score{params::threat_by_minor_mg, params::threat_by_minor_eg} * byMinor +
               Score{params::threat_by_rook_mg, params::threat_by_rook_eg} * byRook +
               Score{params::threat_hanging_mg, params::threat_hanging_eg} * hanging;
    }

    // What a passed pawn is worth beyond its rank: who is closer to it, and
    // whether it can move. Not in the pawn hash, because it depends on the
    // kings and the pieces, which is also why it runs after the piece loop.
    Score passed(Color c) const {
        const Color them = ~c;
        Score score;

        for (Bitboard b = pawns_.passed[c]; b;) {
            const Square s = pop_lsb(b);
            const int r = int(relative_rank(c, s));
            if (r < int(RANK_4)) continue;

            const int w = 5 * r - 13;
            const Square stop = s + pawn_push(c);

            const int theirs = std::min(distance(pos_.square<KING>(them), stop), 5);
            const int ours = std::min(distance(pos_.square<KING>(c), stop), 5);
            score += Score{
                0, (theirs * params::passed_king_them - ours * params::passed_king_us) * w / 4};

            if (!(pos_.pieces() & stop) && !(attacked_[them] & stop))
                score += Score{params::passed_free_mg, params::passed_free_eg} * w;
        }

        return score;
    }

    // Pawn shelter in front of the king, and the enemy pawns coming for it.
    // Measured on the king's file and its two neighbours, because that is the
    // width of the hole a king falls through.
    Score shelter(Color c) const {
        const Square king = pos_.square<KING>(c);
        const File kingFile = file_of(king);

        // Clamped away from the edge so that all three files exist. A king on
        // a1 is sheltered by the a, b and c files either way.
        const File centre = File(std::clamp(int(kingFile), int(FILE_B), int(FILE_G)));

        Score score;

        for (int f = int(centre) - 1; f <= int(centre) + 1; ++f) {
            const Bitboard file = file_bb(File(f));

            score += terms::Shelter[nearest_rank(c, king, file & pos_.pieces(c, PAWN))];
            score += terms::Storm[nearest_rank(c, king, file & pos_.pieces(~c, PAWN))];
        }

        return score;
    }

    // The rank of the pawn in `candidates` closest to the king, counted from
    // the king's point of view, or 0 when there is none. Only pawns in front
    // of the king count: one behind it shelters nothing.
    static int nearest_rank(Color c, Square king, Bitboard candidates) {
        const int r = int(rank_of(king));

        // Guarded. A black king on rank 8 makes the shift below 1ULL << 64,
        // which is undefined rather than zero -- and rank 8 is where the
        // black king starts, so this was wrong in the opening position and
        // nowhere else obvious. The symmetry test found it on the first run.
        const Bitboard ahead =
            c == WHITE ? ~0ULL << (8 * r) : (r >= 7 ? ~0ULL : (1ULL << (8 * (r + 1))) - 1);

        candidates &= ahead;
        if (!candidates) return 0;

        const Square nearest = c == WHITE ? lsb(candidates) : msb(candidates);
        return int(relative_rank(c, nearest));
    }

    Score bishop_pair(Color c) const {
        return pos_.count<BISHOP>(c) >= 2
                   ? Score{params::bishop_pair_mg, params::bishop_pair_eg}
                   : Score{};
    }

    const Position& pos_;
    const pawns::Entry& pawns_;
    Bitboard pawnAttacks_[COLOR_NB]{};
    Bitboard kingZone_[COLOR_NB]{};     // where an attack on the king lands
    Bitboard kingAttacks_[COLOR_NB]{};  // the king's own square and its neighbours

    // Filled in as a side effect of the mobility loop.
    int kingAttackers_[COLOR_NB]{};
    int kingAttackWeight_[COLOR_NB]{};
    int kingZoneAttacks_[COLOR_NB]{};

    // Everything each side attacks, and what its minors and rooks attack on
    // their own, for the threat terms. Pawns and the king are in the first.
    Bitboard attacked_[COLOR_NB]{};
    Bitboard attackedByMinor_[COLOR_NB]{};
    Bitboard attackedByRook_[COLOR_NB]{};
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
