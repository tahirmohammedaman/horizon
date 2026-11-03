// The showcase site (D53). Static: everything is read from the repo at
// build time, and whatever plays on a page runs in the visitor's browser.
import { defineConfig } from "astro/config";
import mdx from "@astrojs/mdx";
import react from "@astrojs/react";

export default defineConfig({
  trailingSlash: "ignore",
  build: { format: "directory" },
  integrations: [mdx(), react()],
});
