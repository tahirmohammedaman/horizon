// The shell: a page switcher and a health line.
//
// Arena, Tests and Nets are M14 and are deliberately absent rather than
// stubbed -- a tab that leads to "coming soon" is worse than no tab.

import { useEffect, useState } from "react";

import { Play } from "./pages/Play";
import { Watch } from "./pages/Watch";

type Page = "play" | "watch";

export function App() {
  const [page, setPage] = useState<Page>("play");
  const [engine, setEngine] = useState<string | null>(null);

  useEffect(() => {
    fetch("/api/health")
      .then((r) => r.json())
      .then((body) => setEngine(body.engine))
      .catch(() => setEngine(null));
  }, []);

  return (
    <div className="app">
      <header>
        <h1>Horizon</h1>
        <nav>
          <button className={page === "play" ? "on" : ""} onClick={() => setPage("play")}>
            Play
          </button>
          <button className={page === "watch" ? "on" : ""} onClick={() => setPage("watch")}>
            Watch
          </button>
        </nav>
        <span className="status">
          {engine ? `${engine} · connected` : "backend unreachable"}
        </span>
      </header>

      {page === "play" ? <Play /> : <Watch />}
    </div>
  );
}
