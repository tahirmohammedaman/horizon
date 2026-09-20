// REST and WebSocket clients.
//
// Both are same-origin: in development Vite proxies /api to the backend, and
// in a deployment the backend serves this bundle. So there is no base URL to
// configure and no CORS to think about from this side.

import type {
  ArchivedGame,
  EngineCatalogue,
  GameState,
  NewGameRequest,
  ServerEvent,
} from "./types";

export class ApiError extends Error {
  constructor(
    readonly status: number,
    message: string,
  ) {
    super(message);
  }
}

async function request<T>(path: string, init?: RequestInit): Promise<T> {
  const response = await fetch(path, {
    ...init,
    headers: { "content-type": "application/json", ...(init?.headers ?? {}) },
  });

  if (!response.ok) {
    let detail = response.statusText;
    try {
      const body = await response.json();
      detail = body.detail ?? detail;
    } catch {
      // A non-JSON error body is still an error; the status carries it.
    }
    throw new ApiError(response.status, detail);
  }

  if (response.status === 204) return undefined as T;
  return (await response.json()) as T;
}

export const api = {
  engines: () => request<EngineCatalogue>("/api/engines"),

  newGame: (body: NewGameRequest) =>
    request<GameState>("/api/games", { method: "POST", body: JSON.stringify(body) }),

  game: (id: string) => request<GameState>(`/api/games/${id}`),

  move: (id: string, uci: string) =>
    request<GameState>(`/api/games/${id}/moves`, {
      method: "POST",
      body: JSON.stringify({ uci }),
    }),

  resign: (id: string) => request<GameState>(`/api/games/${id}/resign`, { method: "POST" }),

  close: (id: string) => request<void>(`/api/games/${id}`, { method: "DELETE" }),

  archive: (source?: string) =>
    request<{ games: ArchivedGame[] }>(`/api/archive${source ? `?source=${source}` : ""}`),

  pgnUrl: (gameId: number) => `/api/archive/${gameId}/pgn`,
};

// ---------------------------------------------------------------------------
// The socket
// ---------------------------------------------------------------------------

type Listener = (event: ServerEvent) => void;

/** A reconnecting socket for one game session.
 *
 * Reconnection matters more here than in most apps: an engine keeps thinking
 * whether or not anyone is listening, so a dropped socket that never comes
 * back leaves a game visibly frozen while it is in fact still being played.
 * On reconnect the server's first message is the whole state, so there is
 * nothing to replay.
 */
export class GameSocket {
  private socket: WebSocket | null = null;
  private listeners = new Set<Listener>();
  private closed = false;
  private retry = 0;
  private timer: number | null = null;

  constructor(private readonly gameId: string) {
    this.connect();
  }

  private connect(): void {
    if (this.closed) return;

    const scheme = location.protocol === "https:" ? "wss" : "ws";
    const socket = new WebSocket(`${scheme}://${location.host}/api/games/${this.gameId}/ws`);
    this.socket = socket;

    socket.onmessage = (event) => {
      try {
        const parsed = JSON.parse(event.data) as ServerEvent;
        for (const listener of this.listeners) listener(parsed);
      } catch {
        // Not our message.
      }
    };

    socket.onopen = () => {
      this.retry = 0;
    };

    socket.onclose = () => {
      if (this.closed) return;
      // Back off, but not past a few seconds: the page is useless while
      // disconnected and a user is watching it.
      const delay = Math.min(250 * 2 ** this.retry++, 4000);
      this.timer = window.setTimeout(() => this.connect(), delay);
    };
  }

  on(listener: Listener): () => void {
    this.listeners.add(listener);
    return () => this.listeners.delete(listener);
  }

  send(message: object): boolean {
    if (this.socket?.readyState !== WebSocket.OPEN) return false;
    this.socket.send(JSON.stringify(message));
    return true;
  }

  close(): void {
    this.closed = true;
    if (this.timer !== null) window.clearTimeout(this.timer);
    this.socket?.close();
    this.listeners.clear();
  }
}
