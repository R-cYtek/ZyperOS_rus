// The ZyperOS Board, a Cloudflare Worker at https://zyperos.com/board.
//
// It draws every page on the server and keeps everything in one D1
// database (migrations/). GitHub's webhook moves a request's status when its
// PR merges and when a release has it. Setup, secrets and deploy: README.md.
import { withBoardHeader } from "./http.js";
import { boardPage } from "./pages/board.js";
import { notFound } from "./pages/layout.js";

const ROUTES = [
  ["GET", /^\/board\/?$/, () => boardPage()],
];

const ASSET = /^\/board\/[\w.-]+\.(css|js|svg|png|webp)$/;

export default {
  async fetch(req, env, ctx) {
    const url = new URL(req.url);
    if (req.method === "GET" && ASSET.test(url.pathname)) {
      const r = await env.ASSETS.fetch(req);
      if (r.status !== 404) return withBoardHeader(r);
    }
    for (const [method, re, handler] of ROUTES) {
      const m = req.method === method && url.pathname.match(re);
      if (m) return handler(req, env, ctx, m.slice(1), url);
    }
    return notFound();
  },
};
