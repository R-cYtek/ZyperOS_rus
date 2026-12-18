// The consent page: a signed-in person allows a coding tool to use the Board
// as them (OAuth, src/index.js). It shows the tool's name, where it sends
// the person back, and what it may do; the form is bound to this browser
// and works once (the library's consent transaction). The person's page
// lists every tool they allowed, each with Cancel.
import { toolName } from "../mcp/drafts.js";
import { html, redirect, done } from "../http.js";
import { currentPerson } from "../auth/session.js";
import { page, notFound } from "../pages/layout.js";
import { zyper } from "../pages/zyper.js";

export const SCOPE_WORDS = {
  "board:read": "Read the Board as you",
  "board:write": "Change things as you: claim, comment, post, tick Done means",
  "board:approve": "Open your drafts for you to approve in your browser",
};
const SHORT = { "board:read": "Read", "board:write": "change", "board:approve": "approve" };
const refused = msg => page({ title: "Not allowed", status: 403, body: html`<div class="lone">${zyper("tilt")}<h1>${msg}</h1><p><a href="/board">Back to the Board</a></p></div>` });

export async function consentPage(req, env, url) {
  let ask;
  try { ask = await env.OAUTH_PROVIDER.parseAuthRequest(req); } catch { return page({ title: "Not a valid request", status: 400, body: html`<h1>This sign-in request is not valid</h1><p class="sub">Start again from your tool.</p>` }); }
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(url.pathname + url.search));
  if (p.blocked) return refused("This account cannot connect tools");
  const d = await env.OAUTH_PROVIDER.describeConsent(ask);
  const tx = await env.OAUTH_PROVIDER.beginConsent(ask);
  const maint = p.roles.has("maint");
  const r = page({ title: "Allow a tool", person: p, crumb: "Allow a tool", body: html`<div class="gate consent"><h1>Allow ${d.clientName || "this tool"}?</h1>
<p class="sub">It asks to use the Board as <b>${p.name}</b>. When you allow it, it sends you back to <b>${d.redirectHost}</b>${d.redirectIsLoopback ? " (a program on this computer)" : ""}.</p>
${maint ? html`<p class="warn">This tool acts as a maintainer. Its public changes wait for your OK.</p>` : ""}
<form method="post" action="/board/oauth/authorize" class="stack"><input type="hidden" name="handle" value="${tx.handle}">
<ul class="scopes"><li>${SCOPE_WORDS["board:read"]}</li><li>${SCOPE_WORDS["board:write"]}</li></ul>
<label class="check"><input type="checkbox" name="approve" value="1"> ${SCOPE_WORDS["board:approve"]}</label>
<p class="small">Only allow a tool you started yourself. You can cancel it any time on your page. A tool never approves by itself: approving needs your signed-in browser on the Board.</p>
<div class="btns"><button class="btn pri" name="action" value="allow">Allow</button><button class="btn" name="action" value="deny">Cancel</button></div></form></div>` });
  // The library's headers bind the form to this browser and forbid framing
  for (const [k, v] of tx.headers) r.headers.append(k, v);
  r.headers.set("cache-control", "no-store");
  return r;
}

export async function consentAnswer(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  if (p.blocked) return refused("This account cannot connect tools");
  const f = await req.formData();
  const handle = String(f.get("handle") || "");
  try {
    if (f.get("action") !== "allow") {
      const no = await env.OAUTH_PROVIDER.denyConsent(req, handle);
      return new Response(null, { status: 302, headers: no.headers });
    }
    const scope = ["board:read", "board:write", ...(f.get("approve") === "1" ? ["board:approve"] : [])];
    const ok = await env.OAUTH_PROVIDER.approveConsent(req, handle, { scope });
    const client = await env.OAUTH_PROVIDER.lookupClient(ok.request.clientId);
    const name = toolName(client && client.clientName);
    const { redirectTo } = await env.OAUTH_PROVIDER.completeAuthorization({ request: ok.request, userId: String(p.id), scope,
      metadata: { client: name }, props: { personId: p.id, client: name } });
    const h = new Headers(ok.headers);
    h.set("location", redirectTo);
    return new Response(null, { status: 302, headers: h });
  } catch {
    return refused("This form ran out or was not opened here. Start again from your tool.");
  }
}

// Every tool of a person, cancelled (a block, a deleted account)
export async function revokeAllGrants(env, personId) {
  const api = env.OAUTH_PROVIDER;
  if (!api) return;
  let cursor;
  do {
    const res = await api.listUserGrants(String(personId), cursor ? { cursor } : {});
    for (const g of res.items) await api.revokeGrant(g.id, String(personId));
    cursor = res.cursor;
  } while (cursor);
}

const day = t => new Date(t * (t < 1e12 ? 1000 : 1)).toLocaleDateString("en-GB", { day: "numeric", month: "short", year: "numeric", timeZone: "UTC" });
export async function connectedTools(env, personId) {
  const api = env.OAUTH_PROVIDER;
  if (!api) return "";
  let items;
  try { ({ items } = await api.listUserGrants(String(personId))); } catch { return html`<div class="box"><h3>Connected tools</h3><p class="small">The list is not available now. Try again later.</p></div>`; }
  return html`<div class="box"><h3>Connected tools</h3>${items.length ? html`<ul class="tools">${items.map(g => html`<li><span><b>${(g.metadata && g.metadata.client) || "A tool"}</b>
<small>${g.scope.map(s => SHORT[s] || s).join(", ")} · since ${day(g.createdAt)}</small></span>
<form method="post" action="/board/me/tools/cancel"><input type="hidden" name="grant" value="${g.id}"><button class="btn small quiet">Cancel</button></form></li>`)}</ul>`
  : html`<p class="small">None. A coding tool connects at ${env.ORIGIN}/board/mcp.</p>`}</div>`;
}
export async function cancelTool(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fme");
  const id = String((await req.formData()).get("grant") || "");
  if (id && env.OAUTH_PROVIDER) await env.OAUTH_PROVIDER.revokeGrant(id, String(p.id));
  return done("/board/me", "saved");
}
