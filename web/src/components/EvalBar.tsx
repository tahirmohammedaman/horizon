// The evaluation bar.
//
// A UCI score is relative to the side that searched, which is what almost
// every eval bar gets wrong -- and the way it goes wrong is subtle, because
// the bar still moves and still looks plausible. It simply mirrors itself
// after every move. The conversion to White's point of view happens once,
// here, and the rest of the UI never sees the relative score.

interface Props {
  scoreCp: number | null;
  mate: number | null;
  /** Whose point of view the score is from -- the side that searched, not
   *  the side to move. UCI scores are relative to the searching side, and
   *  this is the single conversion to White's point of view in the whole
   *  frontend. */
  searchedBy: "white" | "black";
  height?: number;
}

/** Centipawns to a 0..1 share of the bar. The curve is the usual logistic;
 *  what matters is that a 300cp advantage does not fill the whole bar and a
 *  30cp one is still visible. */
function share(cp: number): number {
  return 1 / (1 + Math.exp(-cp / 330));
}

export function EvalBar({ scoreCp, mate, searchedBy, height = 480 }: Props) {
  const sign = searchedBy === "white" ? 1 : -1;

  let whiteShare = 0.5;
  let label = "0.00";

  if (mate !== null) {
    const forWhite = sign * mate;
    whiteShare = forWhite > 0 ? 1 : 0;
    label = `M${Math.abs(mate)}`;
  } else if (scoreCp !== null) {
    const forWhite = sign * scoreCp;
    whiteShare = share(forWhite);
    label = `${forWhite > 0 ? "+" : ""}${(forWhite / 100).toFixed(2)}`;
  }

  return (
    <div className="evalbar" style={{ height }} title={`${label} (White's point of view)`}>
      <div className="evalbar-black" style={{ height: `${(1 - whiteShare) * 100}%` }} />
      <div className="evalbar-white" style={{ height: `${whiteShare * 100}%` }} />
      <span className={whiteShare > 0.5 ? "evalbar-label low" : "evalbar-label high"}>{label}</span>
    </div>
  );
}
