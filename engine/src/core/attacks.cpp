#include "horizon/attacks.h"

#include <algorithm>
#include <cstdlib>

#include "horizon/magic_numbers.h"
#include "horizon/random.h"

namespace horizon {

Magic RookMagics[SQUARE_NB];
Magic BishopMagics[SQUARE_NB];

Bitboard PawnAttacks[COLOR_NB][SQUARE_NB];
Bitboard PseudoAttacks[PIECE_TYPE_NB][SQUARE_NB];

namespace {

// Dense storage the Magic::attacks pointers index into. Sizes are the sum over
// all squares of 2^(relevant occupancy bits): 102400 for rooks, 5248 for
// bishops. Roughly 861 KB combined.
Bitboard RookTable[0x19000];
Bitboard BishopTable[0x1480];

// True when stepping from s by `step` stays on the board and does not wrap
// around an edge. The distance check is what catches wrapping: a knight step
// that crosses from the H file to the A file lands far away in Chebyshev
// distance even though the square index is valid.
//
// Computes distance inline rather than using SquareDistance[][] so magic
// initialisation does not depend on table init order.
constexpr bool safe_destination(Square s, int step) {
    const Square to = Square(int(s) + step);
    if (!is_ok(to)) return false;
    const int df = std::abs(int(file_of(to)) - int(file_of(s)));
    const int dr = std::abs(int(rank_of(to)) - int(rank_of(s)));
    return std::max(df, dr) <= 2;
}

// Reference sliding attack generator: walks each ray until it leaves the board
// or hits an occupied square, which is included (it can be captured). Slow,
// and used only to build the magic tables.
Bitboard sliding_attack(PieceType pt, Square sq, Bitboard occupied) {
    Bitboard attacks = 0;
    const Direction rook_dirs[4] = {NORTH, SOUTH, EAST, WEST};
    const Direction bishop_dirs[4] = {NORTH_EAST, SOUTH_EAST, SOUTH_WEST, NORTH_WEST};

    for (Direction d : (pt == ROOK ? rook_dirs : bishop_dirs)) {
        Square s = sq;
        while (safe_destination(s, d) && !(occupied & s)) {
            s += d;
            attacks |= s;
        }
    }
    return attacks;
}

// Fills `table` with attack sets and `magics` with the constants that index
// them.
//
// For each square: build the relevant-occupancy mask (the ray squares,
// excluding board edges -- a blocker on the edge cannot change what is
// attacked beyond it), enumerate every subset of that mask, and search for a
// multiplier that maps all subsets to distinct indices, or to equal indices
// only where the resulting attack sets happen to match.
//
// `epoch` avoids re-zeroing the table on every failed candidate: an entry is
// stale unless it was written during the current attempt.
void init_magics(PieceType pt, Bitboard table[], Magic magics[]) {
    Bitboard reference[4096];
    int size = 0;

#ifndef HORIZON_PEXT
    Bitboard occupancy[4096];
    int epoch[4096] = {};
    int cnt = 0;
#endif

    for (Square s = SQ_A1; s <= SQ_H8; ++s) {
        const Bitboard edges =
            ((RANK_1_BB | RANK_8_BB) & ~rank_bb(s)) | ((FILE_A_BB | FILE_H_BB) & ~file_bb(s));

        Magic& m = magics[s];
        m.mask = sliding_attack(pt, s, 0) & ~edges;
        m.shift = 64 - unsigned(popcount(m.mask));

        // Each square's block starts where the previous one ended; `size` still
        // holds the previous square's subset count here.
        m.attacks = (s == SQ_A1) ? table : magics[s - 1].attacks + size;

        // Carry-Rippler: walks every subset of m.mask exactly once.
        Bitboard b = 0;
        size = 0;
        do {
            reference[size] = sliding_attack(pt, s, b);
#ifdef HORIZON_PEXT
            m.attacks[_pext_u64(b, m.mask)] = reference[size];
#else
            occupancy[size] = b;
#endif
            size++;
            b = (b - m.mask) & m.mask;
        } while (b);

#ifndef HORIZON_PEXT
        // Try the embedded constant first. It is the output of the search
        // below under the same seed, so it succeeds on the first attempt and
        // init costs a table fill instead of a ~160 ms search.
        auto try_magic = [&](Bitboard candidate) {
            m.magic = candidate;
            ++cnt;
            for (int i = 0; i < size; ++i) {
                const unsigned idx = m.index(occupancy[i]);
                if (epoch[idx] < cnt) {
                    epoch[idx] = cnt;
                    m.attacks[idx] = reference[i];
                } else if (m.attacks[idx] != reference[i]) {
                    return false;  // collision with a different attack set
                }
            }
            return true;
        };

        if (!try_magic(pt == ROOK ? RookMagicNumbers[s] : BishopMagicNumbers[s])) {
            // Only reached if the embedded constants are stale -- i.e. someone
            // changed the seed or the mask construction without regenerating
            // magic_numbers.h. Correctness is preserved; startup gets slower.
            PRNG rng(9219406103ULL + 0x9E3779B97F4A7C15ULL * (unsigned(s) + 1) + unsigned(pt));

            do {
                // A magic worth trying spreads the mask's bits across the top
                // byte; candidates that do not are rejected immediately rather
                // than after a full collision scan.
                Bitboard candidate;
                do {
                    candidate = rng.sparse_rand<Bitboard>();
                } while (popcount((candidate * m.mask) >> 56) < 6);

                if (try_magic(candidate)) break;
            } while (true);
        }
#endif
    }
}

}  // namespace

namespace attacks {

void init() {
    init_magics(ROOK, RookTable, RookMagics);
    init_magics(BISHOP, BishopTable, BishopMagics);

    for (Square s = SQ_A1; s <= SQ_H8; ++s) {
        PawnAttacks[WHITE][s] = horizon::pawn_attacks_bb<WHITE>(square_bb(s));
        PawnAttacks[BLACK][s] = horizon::pawn_attacks_bb<BLACK>(square_bb(s));

        for (int step : {-9, -8, -7, -1, 1, 7, 8, 9})
            if (safe_destination(s, step)) PseudoAttacks[KING][s] |= Square(int(s) + step);

        for (int step : {-17, -15, -10, -6, 6, 10, 15, 17})
            if (safe_destination(s, step)) PseudoAttacks[KNIGHT][s] |= Square(int(s) + step);

        PseudoAttacks[BISHOP][s] = attacks_bb<BISHOP>(s, 0);
        PseudoAttacks[ROOK][s] = attacks_bb<ROOK>(s, 0);
        PseudoAttacks[QUEEN][s] = PseudoAttacks[BISHOP][s] | PseudoAttacks[ROOK][s];
    }
}

}  // namespace attacks

}  // namespace horizon
