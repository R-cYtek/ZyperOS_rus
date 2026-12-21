// The Board's emails (DESIGN.md 11.87): the page's ground, one card with
// Zyper looking over its edge, the news, the post with its five marks, and
// one lime button. The colors are the design system's two themes (THEMES,
// from tools/designdef.py). Mail programs drop style sheets, so Beard is
// written on each element, and Salt & Pepper is a style sheet for those that
// keep one. No picture carries meaning: with pictures off it reads the same.
import { html, raw } from "./http.js";
import { THEMES } from "./gen/readme-art.js";
import { ASSET_V } from "./gen/assets.js";
import { STATUS, STEPS, versionOf } from "./pages/parts.js";
import { trIn } from "./i18n.js";

const L = THEMES.light, D = THEMES.dark;
const FONT = "Lexend,'Avenir Next',-apple-system,'Segoe UI',Roboto,Helvetica,Arial,sans-serif";
const DARK = raw(`:root{color-scheme:light dark;supported-color-schemes:light dark}
@media (max-width:480px){.pad{padding:24px 20px!important}.news{font-size:21px!important}}
@media (prefers-color-scheme:dark){
.ground{background:${D.ground}!important}.card{background:${D.surface}!important;border-color:${D.edge}!important}
.post{background:${D.ground}!important;border-color:${D.edge}!important}.text{color:${D.text}!important}
.soft{color:${D["text-soft"]}!important}.dim{color:${D["text-dim"]}!important}
.off{background:${D.track}!important}.btn{border-color:${D["accent-ink"]}!important}}`);

const s = v => raw(`style="${v}"`);

// The post as the Board shows it: its number and title, and where it is
function postBox(r, code) {
  const cur = STEPS.indexOf(r.status), v = versionOf(r);
  const marks = cur < 0 ? "" : html`<table role="presentation" cellpadding="0" cellspacing="0" border="0" aria-hidden="true"><tr>${STEPS.map((k, i) => html`${i ? html`<td width="4" ${s("width:4px;font-size:0;line-height:0")}></td>` : ""}<td class="${i <= cur ? "on" : "off"}" width="24" height="5" ${s(`width:24px;height:5px;border-radius:2px;background:${i <= cur ? L.accent : L.track};font-size:0;line-height:0`)}>&nbsp;</td>`)}</tr></table>`;
  return html`<table role="presentation" width="100%" cellpadding="0" cellspacing="0" border="0"><tr><td class="post" ${s(`padding:14px 16px;background:${L.ground};border:1px solid ${L.edge};border-radius:9px`)}>
<p class="text" ${s(`margin:0 0 10px;font:600 16px/1.4 ${FONT};color:${L.text}`)}><span class="dim" ${s(`font-weight:400;color:${L["text-dim"]}`)}>#${r.id}</span> ${r.title}</p>
${marks}<p class="soft" ${s(`margin:${cur < 0 ? 0 : 8}px 0 0;font:400 14px/1.4 ${FONT};color:${L["text-soft"]}`)}>${trIn(code, STATUS[r.status] || STATUS.new)}${v ? " " + v : ""}</p>
</td></tr></table>`;
}

// news: the one thing it says. post: the request it is about. body: more
// words, under the news. button: { href, label }. foot: the small line.
export function letter({ code, title, news, body = "", post = null, button, after = "", foot = "", origin = "https://zyperos.com" }) {
  return String(html`<!DOCTYPE html>
<html lang="${code}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="light dark">
<meta name="supported-color-schemes" content="light dark">
<title>${title}</title>
<style>${DARK}</style>
</head>
<body class="ground" ${s(`margin:0;padding:0;background:${L.ground};-webkit-text-size-adjust:100%`)}>
<table role="presentation" class="ground" width="100%" cellpadding="0" cellspacing="0" border="0" ${s(`background:${L.ground}`)}><tr><td align="center" ${s("padding:28px 16px 40px")}>
<table role="presentation" width="100%" cellpadding="0" cellspacing="0" border="0" ${s("max-width:560px")}>
<tr><td valign="bottom" ${s("padding:0 0 12px 4px")}><a href="${origin}/board" class="text" ${s(`font:600 20px/1.2 ${FONT};letter-spacing:-.4px;color:${L.text};text-decoration:none`)}>ZyperOS Board</a></td>
<td width="90" valign="bottom" align="right" ${s("width:90px;padding:0 20px 0 0")}><img src="${`${origin}/board/zyper-mail.png?v=${ASSET_V.mail}`}" width="90" height="${ASSET_V.mailH}" alt="" ${s("display:block;border:0")}></td></tr>
<tr><td colspan="2" class="card pad" ${s(`padding:32px;background:${L.surface};border:1px solid ${L.edge};border-radius:14px`)}>
<h1 class="text news" ${s(`margin:0 0 20px;font:600 24px/1.3 ${FONT};letter-spacing:-.4px;color:${L.text}`)}>${news}</h1>
${body ? html`<p class="soft" ${s(`margin:-8px 0 20px;font:400 16px/1.55 ${FONT};color:${L["text-soft"]}`)}>${body}</p>` : ""}${post ? postBox(post, code) : ""}
<table role="presentation" cellpadding="0" cellspacing="0" border="0" ${s(`margin:${post ? 20 : 0}px 0 0`)}><tr><td class="btn" bgcolor="${L.accent}" ${s(`background:${L.accent};border:1px solid ${L["accent-ink"]};border-radius:12px`)}><a href="${button.href}" ${s(`display:inline-block;padding:13px 22px;font:600 16px/1.25 ${FONT};color:${L["on-accent"]};text-decoration:none`)}>${button.label}</a></td></tr></table>
${after ? html`<p class="soft" ${s(`margin:20px 0 0;font:400 15px/1.55 ${FONT};color:${L["text-soft"]}`)}>${after}</p>` : ""}</td></tr>
${foot ? html`<tr><td colspan="2" class="dim" ${s(`padding:16px 4px 0;font:400 13.5px/1.55 ${FONT};color:${L["text-dim"]}`)}>${foot}</td></tr>` : ""}
</table></td></tr></table>
</body>
</html>`);
}
