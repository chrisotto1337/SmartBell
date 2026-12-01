import preact from "@preact/preset-vite";
import { defineConfig } from "vite";

export default defineConfig({
  plugins: [preact()],
  server: {
    // During `npm run dev -w app`, forward API calls to `wrangler dev`.
    proxy: { "/api": "http://localhost:8787" },
  },
  build: {
    target: "es2022",
    rollupOptions: {
      input: { app: "index.html", sim: "sim/index.html", welcome: "welcome/index.html" },
    },
  },
});
