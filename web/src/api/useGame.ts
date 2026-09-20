// One live game, as a hook.
//
// Play and Watch differ in what they draw, not in how they talk to the
// server, so both use this: create a session, open its socket, keep the last
// state and the last `info` line per side, and send moves.

import { useCallback, useEffect, useRef, useState } from "react";

import { ApiError, GameSocket, api } from "./client";
import type { Color, GameState, NewGameRequest, SearchInfo, ServerEvent } from "./types";

export interface LiveGame {
  state: GameState | null;
  info: Partial<Record<Color, SearchInfo>>;
  error: string | null;
  connected: boolean;
  play: (uci: string) => void;
  resign: () => void;
  start: (request: NewGameRequest) => Promise<void>;
  stop: () => void;
}

export function useGame(): LiveGame {
  const [state, setState] = useState<GameState | null>(null);
  const [info, setInfo] = useState<Partial<Record<Color, SearchInfo>>>({});
  const [error, setError] = useState<string | null>(null);
  const [connected, setConnected] = useState(false);

  const socket = useRef<GameSocket | null>(null);

  const stop = useCallback(() => {
    socket.current?.close();
    socket.current = null;
    setConnected(false);
  }, []);

  // A session left open holds an engine process, so close it on the way out.
  useEffect(() => stop, [stop]);

  const start = useCallback(
    async (request: NewGameRequest) => {
      stop();
      setError(null);
      setInfo({});
      setState(null);

      try {
        const game = await api.newGame(request);
        setState(game);

        const ws = new GameSocket(game.id);
        socket.current = ws;
        setConnected(true);

        ws.on((event: ServerEvent) => {
          switch (event.type) {
            case "state":
              setState(event.game);
              break;
            case "info":
              setInfo((current) => ({ ...current, [event.side]: event.info }));
              break;
            case "rejected":
            case "error":
              setError(event.message);
              break;
            case "closed":
              setConnected(false);
              break;
          }
        });
      } catch (exc) {
        setError(exc instanceof ApiError ? exc.message : String(exc));
      }
    },
    [stop],
  );

  const play = useCallback(
    (uci: string) => {
      setError(null);
      const sent = socket.current?.send({ type: "move", uci });
      if (!sent && state) {
        // The socket is reconnecting. REST is the same operation and the
        // resulting state comes back over the socket anyway.
        api.move(state.id, uci).catch((exc) => setError(String(exc.message ?? exc)));
      }
    },
    [state],
  );

  const resign = useCallback(() => {
    const sent = socket.current?.send({ type: "resign" });
    if (!sent && state) api.resign(state.id).catch(() => undefined);
  }, [state]);

  return { state, info, error, connected, play, resign, start, stop };
}
