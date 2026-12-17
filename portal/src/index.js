// The ZyperOS Board, a Cloudflare Worker at https://zyperos.com/board.
//
// It draws every page on the server and keeps everything in one D1
// database (migrations/). GitHub's webhook moves a request's status when its
// PR merges and when a release has it. Setup, secrets and deploy: README.md.
import { withBoardHeader, sameOrigin, redirect } from "./http.js";
import { askLink, openLink, confirmLink, useCode, namePage, saveName, signinPage } from "./auth/email.js";
import { endSession } from "./auth/session.js";
import { start as oauthStart, callback as oauthCallback } from "./auth/oauth.js";
import { mePage, setNotify } from "./pages/me.js";
import { boardPage } from "./pages/board.js";
import { notFound } from "./pages/layout.js";

const ROUTES = [
  ["GET", /^\/board\/?$/, () => boardPage()],
  ["GET", /^\/board\/signin$/, (req, env, ctx, m, url) => signinPage(req, env, url)],
  ["POST", /^\/board\/signin\/email$/, (req, env) => askLink(req, env)],
  ["GET", /^\/board\/signin\/email\/([\w-]+)$/, (req, env, ctx, m, url) => openLink(req, env, m[0], url)],
  ["POST", /^\/board\/signin\/email\/([\w-]+)$/, (req, env, ctx, m) => confirmLink(req, env, m[0])],
  ["POST", /^\/board\/signin\/code$/, (req, env) => useCode(req, env)],
  ["GET", /^\/board\/signin\/name$/, (req, env, ctx, m, url) => namePage(req, env, url)],
  ["POST", /^\/board\/signin\/name$/, (req, env) => saveName(req, env)],
  ["GET", /^\/board\/signin\/(discord|github)$/, (req, env, ctx, m, url) => oauthStart(req, env, m[0], url)],
  ["GET", /^\/board\/signin\/(discord|github)\/callback$/, (req, env, ctx, m, url) => oauthCallback(req, env, m[0], url)],
  ["GET", /^\/board\/me$/, (req, env) => mePage(req, env)],
  ["POST", /^\/board\/me\/notify$/, (req, env) => setNotify(req, env)],
  ["POST", /^\/board\/signout$/, async (req, env) => redirect("/board", { "set-cookie": await endSession(req, env) })],
];

const ASSET = /^\/board\/[\w.-]+\.(css|js|svg|png|webp)$/;

export default {
  async fetch(req, env, ctx) {
    const url = new URL(req.url);
    if (req.method === "GET" && ASSET.test(url.pathname)) {
      const r = await env.ASSETS.fetch(req);
      if (r.status !== 404) return withBoardHeader(r);
    }
    if (!sameOrigin(req, env)) return new Response("Not from the Board", { status: 403, headers: { "x-board": "1" } });
    for (const [method, re, handler] of ROUTES) {
      const m = req.method === method && url.pathname.match(re);
      if (m) return handler(req, env, ctx, m.slice(1), url);
    }
    return notFound();
  },
};
