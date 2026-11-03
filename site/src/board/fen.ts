// Reading a FEN's piece placement into 64 squares.
//
// This is the whole of the frontend's knowledge of chess, and it is
// deliberately not knowledge of the *rules*: it says what is standing where,
// which is what drawing a board requires. What can move, whether the king is
// in check and whether the game is over all come from the engine (D5) -- the
// board never computes a destination, it only draws the ones it was given.

export type PieceLetter =
  | "P" | "N" | "B" | "R" | "Q" | "K"
  | "p" | "n" | "b" | "r" | "q" | "k";

/** Squares in the order a1..h1, a2..h2, ... h8, matching the engine's own
 *  numbering so that a UCI square string and an index agree. */
export type Placement = (PieceLetter | null)[];

export const FILES = ["a", "b", "c", "d", "e", "f", "g", "h"] as const;

export function squareName(index: number): string {
  return FILES[index & 7] + String((index >> 3) + 1);
}

export function squareIndex(name: string): number {
  const file = name.charCodeAt(0) - 97;
  const rank = name.charCodeAt(1) - 49;
  return rank * 8 + file;
}

const PIECES = new Set("PNBRQKpnbrqk");

/** The placement field of a FEN, as 64 entries. Anything unparseable gives an
 *  empty board rather than a throw: a half-drawn board is a better failure
 *  than a blank page, and the state will be replaced by the next message. */
export function parsePlacement(fen: string): Placement {
  const squares: Placement = new Array(64).fill(null);
  const field = fen.trim().split(/\s+/)[0];
  if (!field) return squares;

  let rank = 7;
  let file = 0;

  for (const ch of field) {
    if (ch === "/") {
      rank -= 1;
      file = 0;
    } else if (ch >= "1" && ch <= "8") {
      file += Number(ch);
    } else if (PIECES.has(ch)) {
      if (rank < 0 || rank > 7 || file < 0 || file > 7) return new Array(64).fill(null);
      squares[rank * 8 + file] = ch as PieceLetter;
      file += 1;
    } else {
      return new Array(64).fill(null);
    }
  }

  return squares;
}

export function isWhitePiece(piece: PieceLetter): boolean {
  return piece === piece.toUpperCase();
}

/** Where the king of a colour stands, for drawing the check highlight. The
 *  engine says *whether* it is check; this only finds the square to shade. */
export function kingSquare(placement: Placement, white: boolean): number | null {
  const letter = white ? "K" : "k";
  const index = placement.indexOf(letter as PieceLetter);
  return index === -1 ? null : index;
}
