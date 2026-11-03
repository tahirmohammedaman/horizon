// The showcase site (D53). Static: everything is read from the repo at
// build time, and whatever plays on a page runs in the visitor's browser.
import { fileURLToPath } from "node:url";
import { defineConfig } from "astro/config";
import mdx from "@astrojs/mdx";
import react from "@astrojs/react";

const repo = fileURLToPath(new URL("..", import.meta.url));

export default defineConfig({
  trailingSlash: "ignore",
  build: { format: "directory" },
  integrations: [mdx(), react()],
  vite: {
    // The board component lives in web/src; web/ has its own node_modules,
    // and two copies of React would break hooks.
    resolve: { dedupe: ["react", "react-dom"] },
    server: { fs: { allow: [repo] } },
  },
});
