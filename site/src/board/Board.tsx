// The board: 64 squares and 32 pieces, drawn as one SVG.
//
// It knows how to draw a position and how to let you pick a move out of a
// list. It does not know what a legal move is -- `legal` comes from the
// engine (D5). Moved here from the retired web/ app (D56); the site draws
// it to static SVG at build time, and the Play page (G20) will use it live. Everything the board decides is
// about pixels: which square was clicked, which ones to highlight, and which
// way up to draw.

import { useMemo, useState } from "react";

import { Piece } from "./Piece";
import { isWhitePiece, kingSquare, parsePlacement, squareIndex, squareName } from "./fen";

/** A legal move as the engine lists it (`moves`): never computed here. */
export interface LegalMove {
  uci: string;
  san: string;
}

const LIGHT = "#e9e2d0";
const DARK = "#7f9a68";

/** The dark squares as one path. a1 is dark, and the pattern is the same
 *  seen from either side, so the orientation doesn't change it. */
function darkSquares(sq: number): string {
  let d = "";
  for (let row = 0; row < 8; row++)
    for (let col = (row + 1) % 2; col < 8; col += 2) d += `M${col * sq} ${row * sq}h${sq}v${sq}h-${sq}z`;
  return d;
}

interface Props {
  fen: string;
  legal: LegalMove[];
  /** White at the bottom when true. */
  orientation?: "white" | "black";
  /** Null when the board is a spectator's: pieces are not draggable. */
  onMove?: (uci: string) => void;
  lastMove?: string | null;
  check?: boolean;
  /** Whose turn it is, so only that side's pieces can be picked up. */
  sideToMove?: "white" | "black";
  size?: number;
  /** What a screen reader hears; the page says what the position is. */
  label?: string;
}

export function Board({
  fen,
  legal,
  orientation = "white",
  onMove,
  lastMove,
  check = false,
  sideToMove = "white",
  size = 480,
  label = "chess board",
}: Props) {
  const [selected, setSelected] = useState<number | null>(null);
  const [promotion, setPromotion] = useState<{ from: number; to: number; options: LegalMove[] } | null>(
    null,
  );

  const placement = useMemo(() => parsePlacement(fen), [fen]);
  const square = size / 8;

  // Where each selected piece may go, straight off the engine's list.
  const targets = useMemo(() => {
    if (selected === null) return new Map<number, LegalMove[]>();
    const from = squareName(selected);
    const map = new Map<number, LegalMove[]>();
    for (const move of legal) {
      if (!move.uci.startsWith(from)) continue;
      const to = squareIndex(move.uci.slice(2, 4));
      const existing = map.get(to);
      if (existing) existing.push(move);
      else map.set(to, [move]);
    }
    return map;
  }, [legal, selected]);

  const movable = useMemo(() => {
    const set = new Set<number>();
    for (const move of legal) set.add(squareIndex(move.uci.slice(0, 2)));
    return set;
  }, [legal]);

  const checkedKing = check ? kingSquare(placement, sideToMove === "white") : null;
  const lastFrom = lastMove ? squareIndex(lastMove.slice(0, 2)) : null;
  const lastTo = lastMove ? squareIndex(lastMove.slice(2, 4)) : null;

  // Screen position of a square index, honouring the orientation.
  const position = (index: number) => {
    const file = index & 7;
    const rank = index >> 3;
    const x = orientation === "white" ? file : 7 - file;
    const y = orientation === "white" ? 7 - rank : rank;
    return { x: x * square, y: y * square };
  };

  const handleClick = (index: number) => {
    if (!onMove) return;

    if (promotion) {
      setPromotion(null);
      return;
    }

    const options = targets.get(index);
    if (selected !== null && options && options.length > 0) {
      // Several moves from the same square to the same square means a
      // promotion, and the piece is the user's choice -- guessing a queen is
      // wrong often enough to be worth one extra click.
      if (options.length > 1) {
        setPromotion({ from: selected, to: index, options });
      } else {
        onMove(options[0].uci);
        setSelected(null);
      }
      return;
    }

    setSelected(movable.has(index) && index !== selected ? index : null);
  };

  const choosePromotion = (move: LegalMove) => {
    onMove?.(move.uci);
    setPromotion(null);
    setSelected(null);
  };

  return (
    <div className="board-wrap" style={{ width: size }}>
      <svg
        viewBox={`0 0 ${size} ${size}`}
        width={size}
        height={size}
        className="board"
        role="img"
        aria-label={label}
      >
        {/* The squares: the board in the light colour, the 32 dark squares
            as one path over it. */}
        <rect width={size} height={size} fill={LIGHT} className="sq-l" />
        <path d={darkSquares(square)} fill={DARK} className="sq-d" />

        {[lastFrom, lastTo].map((index, n) =>
          index === null ? null : (
            <rect
              key={`last-${n}`}
              {...position(index)}
              width={square}
              height={square}
              fill="#f2d16b"
              opacity={0.45}
              className="last"
            />
          ),
        )}

        {checkedKing !== null && (
          <rect
            {...position(checkedKing)}
            width={square}
            height={square}
            fill="#d94f4f"
            opacity={0.6}
          />
        )}

        {selected !== null && (
          <rect
            {...position(selected)}
            width={square}
            height={square}
            fill="#5b8cc8"
            opacity={0.5}
          />
        )}

        {[...targets.keys()].map((index) => {
          const { x, y } = position(index);
          const occupied = placement[index] !== null;
          return occupied ? (
            <circle
              key={`t-${index}`}
              cx={x + square / 2}
              cy={y + square / 2}
              r={square * 0.44}
              fill="none"
              stroke="#1f2a1c"
              strokeWidth={square * 0.07}
              opacity={0.42}
            />
          ) : (
            <circle
              key={`t-${index}`}
              cx={x + square / 2}
              cy={y + square / 2}
              r={square * 0.16}
              fill="#1f2a1c"
              opacity={0.32}
            />
          );
        })}

        <g className="pieces">
          {placement.map((piece, index) => {
            if (!piece) return null;
            const { x, y } = position(index);
            return (
              <g key={`p-${index}`} className="pc" data-sq={index} transform={`translate(${x},${y})`}>
                <Piece piece={piece} size={square} />
              </g>
            );
          })}
        </g>

        {/* Click targets last, so nothing is drawn over them; only on a
            board you can move on. */}
        {onMove &&
          Array.from({ length: 64 }, (_, index) => {
            const { x, y } = position(index);
            return (
              <rect
                key={`hit-${index}`}
                x={x}
                y={y}
                width={square}
                height={square}
                fill="transparent"
                style={{ cursor: "pointer" }}
                onClick={() => handleClick(index)}
              />
            );
          })}

        {/* Coordinates, tucked into the corner of the edge squares: ranks
            down the left-hand column, files along the bottom row, each drawn
            in the other square colour so it stays readable on both. */}
        {Array.from({ length: 8 }, (_, n) => {
          // Screen row n and screen column n, in board terms.
          const rankIndex = orientation === "white" ? 7 - n : n;
          const fileIndex = orientation === "white" ? n : 7 - n;

          const leftFile = orientation === "white" ? 0 : 7;
          const bottomRank = orientation === "white" ? 0 : 7;

          const rankOnLight = (leftFile + rankIndex) % 2 === 1;
          const fileOnLight = (fileIndex + bottomRank) % 2 === 1;

          return (
            <g key={`coord-${n}`} pointerEvents="none" fontSize={square * 0.2} fontWeight={600}>
              <text
                x={square * 0.08}
                y={n * square + square * 0.26}
                fill={rankOnLight ? DARK : LIGHT}
                className={rankOnLight ? "co-d" : "co-l"}
              >
                {String(rankIndex + 1)}
              </text>
              <text
                x={n * square + square * 0.8}
                y={size - square * 0.08}
                fill={fileOnLight ? DARK : LIGHT}
                className={fileOnLight ? "co-d" : "co-l"}
              >
                {"abcdefgh"[fileIndex]}
              </text>
            </g>
          );
        })}
      </svg>

      {promotion && (
        <div className="promotion" role="dialog" aria-label="choose a promotion piece">
          {promotion.options.map((move) => {
            const letter = move.uci[4] ?? "q";
            const white = isWhitePiece((placement[promotion.from] ?? "P") as never);
            return (
              <button key={move.uci} onClick={() => choosePromotion(move)} title={move.san}>
                <svg viewBox="0 0 45 45" width={44} height={44}>
                  <Piece piece={(white ? letter.toUpperCase() : letter) as never} size={45} />
                </svg>
              </button>
            );
          })}
        </div>
      )}
    </div>
  );
}
