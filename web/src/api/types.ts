// The shapes the backend sends. Kept in one file so that a change to the
// server's JSON breaks the build in one place rather than in six components.

export type Color = "white" | "black";
export type Mode = "play" | "watch";

export interface LegalMove {
  uci: string;
  san: string;
}

export interface PlayedMove {
  uci: string;
  san: string;
  by: string;
  scoreCp: number | null;
  mate: number | null;
  depth: number;
  timeMs: number;
}

export interface ClockState {
  initialMs: number;
  incrementMs: number;
  whiteMs: number;
  blackMs: number;
}

export interface GameState {
  id: string;
  mode: Mode;
  humanColor: Color | null;
  level: number;
  nodes: number;
  white: string;
  black: string;
  engineName: string;
  startFen: string;
  fen: string;
  sideToMove: Color;
  check: boolean;
  moves: string[];
  san: string[];
  history: PlayedMove[];
  legal: LegalMove[];
  result: string;
  termination: string;
  over: boolean;
  clock: ClockState | null;
  engineToMove: boolean;
  storedGameId: number | null;
}

export interface SearchInfo {
  depth: number;
  seldepth: number;
  scoreCp: number | null;
  mate: number | null;
  nodes: number;
  nps: number;
  hashfull: number;
  timeMs: number;
  pv: string[];
}

export type ServerEvent =
  | { type: "state"; game: GameState }
  | { type: "move"; move: PlayedMove }
  | { type: "info"; side: Color; info: SearchInfo }
  | { type: "rejected"; message: string }
  | { type: "error"; message: string }
  | { type: "closed" }
  | { type: "pong" };

export interface NewGameRequest {
  mode?: Mode;
  color?: Color | "random";
  level?: number;
  initialMs?: number | null;
  incrementMs?: number;
  startFen?: string | null;
}

export interface EngineCatalogue {
  engines: { id: string; name: string; eval: string }[];
  levels: { level: number; nodes: number }[];
}

export interface ArchivedGame {
  id: number;
  createdAt: string | null;
  finishedAt: string | null;
  source: Mode;
  white: string;
  black: string;
  result: string;
  termination: string;
  plyCount: number;
}
