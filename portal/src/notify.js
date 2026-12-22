// Updates: what a person hears when something they care about moves. Each
// becomes a row (the bell lists them), then goes out the way the person
// signs in: a Discord message from Zyper, or an email.
import { html, redirect } from "./http.js";
import { timeTag } from "./when.js";
import { currentPerson } from "./auth/session.js";
import { page } from "./pages/layout.js";
import { now } from "./db.js";
import { mailOn, sendMail } from "./mail.js";
import { letter, split } from "./letter.js";
import { tr, tk, trIn, trStored, negotiate, okLang } from "./i18n.js";

// to: 'reporter' | 'followers' | 'claimers' | a person id | an array of those.
// The person whose action it was is not told about it. The text is stored in
// English (made with en(), src/i18n.js); each person reads it in their own
// language, on the bell and in Zyper's message or the email.
export async function notify(env, ctx, requestId, text, { to = "followers", actor = 0, origin = false } = {}) {
  const db = env.DB, ids = new Set();
  for (const t of [].concat(to)) {
    let rows = [];
    if (t === "reporter") rows = (await db.prepare("SELECT person_id AS id FROM requests WHERE id = ? AND person_id IS NOT NULL").bind(requestId).all()).results;
    else if (t === "followers") rows = (await db.prepare("SELECT person_id AS id FROM follows WHERE request_id = ?").bind(requestId).all()).results;
    else if (t === "claimers") rows = (await db.prepare("SELECT person_id AS id FROM claim_people WHERE request_id = ?").bind(requestId).all()).results;
    else if (typeof t === "number") rows = [{ id: t }];
    rows.forEach(r => ids.add(r.id));
  }
  ids.delete(actor);
  // A reporter with no Board account, whose post is linked to their Discord
  // account (Zyper's forms, the imports): a DM with the link, and how to
  // follow it or stop these, only for the steps that pass origin (Accepted,
  // Closed, Merged, Ready to test, Released, an ask: the maintainers' and the
  // releases' own words, never another person's name)
  if (origin) {
    // In the language they wrote it in, as the translation found it
    const o = await db.prepare("SELECT origin_id, lang FROM requests WHERE id = ? AND person_id IS NULL AND origin_provider = 'discord'").bind(requestId).first();
    if (o && /^\d{15,25}$/.test(String(o.origin_id)) && env.DISCORD_TOKEN) {
      const link = `${env.ORIGIN}/board/${requestId}`, code = o.lang && o.lang !== "?" ? negotiate(o.lang) : "en";
      ctx.waitUntil(discordMessage(env, String(o.origin_id), `${plain(trStored(text, code))}\n${link}\n${trIn(code, "Sign in to the Board with Discord to follow it, or to turn these messages off: {link}", { link: `${env.ORIGIN}/board/signin` })}`).catch(() => {}));
    }
  }
  if (!ids.size) return [];
  const t = now();
  await db.batch([...ids].map(id => db.prepare("INSERT INTO updates (person_id, request_id, text, created_at) SELECT ?, ?, ?, ? FROM people WHERE id = ? AND deleted_at IS NULL")
    .bind(id, requestId, text, t, id)));
  ctx.waitUntil(deliver(env, [...ids]).catch(() => {}));
  return [...ids];
}

// How a person hears about what they follow, in words
export async function heardBy(db, personId) {
  const p = await db.prepare(`SELECT p.email, p.notify, (SELECT 1 FROM identities WHERE person_id = p.id AND provider = 'discord') AS discord
    FROM people p WHERE p.id = ?`).bind(personId).first();
  if (!p || !p.notify) return null;
  return p.discord ? tk("a Discord message from Zyper") : p.email ? tk("an email") : null;
}

const short = (s, n) => (s.length > n ? s.slice(0, n - 1).trimEnd() + "…" : s);

// Send each person's unsent updates once. A message that cannot go (no email,
// Discord refuses, messages off) stays on the bell and is never tried again.
export async function deliver(env, personIds) {
  const db = env.DB;
  for (const pid of personIds) {
    const rows = (await db.prepare(`SELECT u.id, u.text, u.request_id, r.title, r.status, r.ready_in, r.released_in FROM updates u LEFT JOIN requests r ON r.id = u.request_id
      WHERE u.person_id = ? AND u.sent = 0 ORDER BY u.id`).bind(pid).all()).results;
    if (!rows.length) continue;
    await db.prepare(`UPDATE updates SET sent = 1 WHERE person_id = ? AND id IN (${rows.map(() => "?").join(",")})`).bind(pid, ...rows.map(r => r.id)).run();
    const p = await db.prepare(`SELECT p.email, p.notify, p.blocked, p.lang,
        (SELECT provider_id FROM identities WHERE person_id = p.id AND provider = 'discord') AS discord
      FROM people p WHERE p.id = ? AND p.deleted_at IS NULL`).bind(pid).first();
    if (!p || !p.notify || p.blocked) continue;
    const code = okLang(p.lang);
    for (const u of rows) {
      const link = `${env.ORIGIN}/board/${u.request_id}`, text = trStored(u.text, code);
      try {
        if (p.discord) await discordMessage(env, p.discord, `${plain(text)}\n${link}`);
        // Email only when there is a way to send it (src/mail.js)
        else if (p.email && mailOn(env)) await sendMail(env, {
          to: p.email, from: { email: "board@zyperos.com", name: "ZyperOS Board" },
          subject: `#${u.request_id} ${short(u.title || "", 60)}: ${short(text.replace(/[.。]\s.*$/, "").replace(/[.。]$/, ""), 70)}`,
          text: `${text}

${u.title || ""}
${link}

${trIn(code, "To stop these messages: {link}", { link: `${env.ORIGIN}/board/me` })}
`,
          html: letter({
            code, origin: env.ORIGIN, title: text, news: split(text)[0], body: split(text)[1],
            post: u.title ? { id: u.request_id, title: u.title, status: u.status, ready_in: u.ready_in, released_in: u.released_in } : null,
            button: { href: link, label: trIn(code, "Open #{id}", { id: u.request_id }) },
            foot: trIn(code, "To stop these messages: {link}", { link: html`<a href="${env.ORIGIN + "/board/me"}" style="color:inherit">${trIn(code, "your page on the board")}</a>` }),
          }),
        });
      } catch (e) { console.error("update", u.id, "not sent:", e.message); }
    }
  }
}

// Names are people's own text: in Zyper's messages they stay plain, never a link
const plain = s => s.replace(/[\\*_~`|>[\]()#-]/g, c => "\\" + c).replace(/:\/\//g, ":​//").replace(/\b(www)\./gi, "$1​.");

async function discordMessage(env, userId, content) {
  const h = { Authorization: "Bot " + env.DISCORD_TOKEN, "content-type": "application/json" };
  const signal = () => AbortSignal.timeout(Number(env.DISCORD_TIMEOUT_MS) || 5000);
  const ch = await fetch("https://discord.com/api/v10/users/@me/channels", { method: "POST", headers: h, body: JSON.stringify({ recipient_id: userId }), signal: signal() });
  if (!ch.ok) return;
  const { id } = await ch.json();
  await fetch(`https://discord.com/api/v10/channels/${id}/messages`, { method: "POST", headers: h, body: JSON.stringify({ content, allowed_mentions: { parse: [] } }), signal: signal() });
}

export async function updatesPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fupdates");
  const rows = (await env.DB.prepare(`SELECT u.text, u.created_at, u.seen, u.request_id, r.title FROM updates u LEFT JOIN requests r ON r.id = u.request_id
    WHERE u.person_id = ? ORDER BY u.id DESC LIMIT 100`).bind(p.id).all()).results;
  await env.DB.prepare("UPDATE updates SET seen = 1 WHERE person_id = ? AND seen = 0").bind(p.id).run();
  return page({ title: tr("Updates"), person: { ...p, unread: 0 }, body: html`<h1>${tr("Updates")}</h1>
${rows.length ? html`<ul class="upd">${rows.map(u => html`<li class="${u.seen ? "" : "unseen"}"><a href="${`/board/${u.request_id}`}"><b>${trStored(u.text)}</b><span>#${u.request_id} ${u.title || ""} · ${timeTag(u.created_at)}</span></a></li>`)}</ul>`
  : html`<p class="sub">${tr("Nothing yet. You hear here when something you follow moves.")}</p>`}` });
}
