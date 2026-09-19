// Move and square notation: UCI long algebraic, and SAN.
//
// The engine is the only component in the project that implements chess rules,
// which makes it the only component that can produce SAN -- disambiguation
// needs the legal move list. The backend and the frontend ask for it here
// rather than deriving it themselves.

#ifndef HORIZON_NOTATION_H
#define HORIZON_NOTATION_H

#include <string>

#include "horizon/position.h"
#include "horizon/types.h"

namespace horizon {

std::string square_to_string(Square s);

// UCI long algebraic: "e2e4", "e7e8q", "e1g1" for castling. Internally
// castling is king-takes-rook, so "e1h1" is converted on the way out unless
// `chess960` is set, where the rook square is what the protocol expects.
std::string move_to_uci(Move m, bool chess960 = false);

// Move::none() when the string does not name a legal move in `pos`. Accepts
// both the standard and the king-takes-rook spellings of castling.
Move uci_to_move(const Position& pos, const std::string& str);

// Standard algebraic notation, with check and mate suffixes. Needs a mutable
// position because deciding between "+" and "#" means playing the move.
std::string move_to_san(Position& pos, Move m);

}  // namespace horizon

#endif  // HORIZON_NOTATION_H
