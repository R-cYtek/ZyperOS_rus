// The frame of every Board page: the site's header, the Board's style sheet.
import { html, raw, htmlResponse } from "../http.js";
import { HEADER_HTML, HEADER_CSS } from "../gen/header.js";
import { zyper } from "./zyper.js";
import { ASSET_V } from "../gen/assets.js";

// The Board's own bar under the site's header: the board, the bell, you
function bar(person) {
  return html`<nav class="bbar" aria-label="Board"><a href="/board" class="home">Board</a><span class="sp"></span>
${person && person.roles && person.roles.has("maint") ? html`<a href="/board/inbox">New</a>` : ""}
${person ? html`<a href="/board/updates" class="bell">Updates${person.unread ? html`<b class="count-dot">${person.unread}</b>` : ""}</a><a href="/board/me">${person.name}</a>`
  : person === null ? html`<a href="/board/signin">Sign in</a>` : ""}</nav>`;
}

const DESC = "Bugs and ideas for ZyperOS. Post, vote, and follow each one to its release.";

export function page({ title, body, status = 200, headers = {}, person, description = DESC }) {
  const desc = String(description || DESC).replace(/\s+/g, " ").slice(0, 200);
  return htmlResponse(html`<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>${title} · ZyperOS</title>
<meta name="color-scheme" content="light dark">
<meta name="description" content="${desc}">
<meta property="og:type" content="website">
<meta property="og:site_name" content="ZyperOS">
<meta property="og:title" content="${title} · ZyperOS">
<meta property="og:description" content="${desc}">
<meta property="og:image" content="https://zyperos.com/og.png">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="https://zyperos.com/favicon.svg" type="image/svg+xml">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Lexend:wght@400;600&amp;display=swap">
<style>${raw(HEADER_CSS)}</style>
<link rel="stylesheet" href="${"/board/board.css?v=" + ASSET_V.css}">
</head>
<body>
${raw(HEADER_HTML)}
<div class="wrap0">${bar(person)}</div>
<main class="wrap">${body}</main>
<footer class="wrap foot"><a href="/board/privacy">Privacy</a> · <a href="https://github.com/tarikbc/ZyperOS">Code</a></footer>
<script src="/board/site-header.js" defer></script>
<script src="${"/board/board.js?v=" + ASSET_V.js}" defer></script>
</body>
</html>`, status, headers);
}

export const notFound = () => page({ title: "Not found", status: 404, body: html`<div class="lone">${zyper("tilt")}<h1>Not found</h1><p class="sub">There is nothing here. <a href="/board">Back to the board</a>.</p></div>` });
