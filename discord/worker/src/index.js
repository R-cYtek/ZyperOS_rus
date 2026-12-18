// Zyper, the ZyperOS Discord bot, as a Cloudflare Worker.
//
// Discord sends every slash command here as an HTTP POST (the application's
// Interactions Endpoint URL), signed with the application's Ed25519 key; the
// Worker checks the signature and answers. No gateway connection and no
// server: the Worker runs only when someone uses a command, and once a week
// on its cron to open the "What are you playing?" thread and to tell the
// moderators how many members picked each onboarding answer.
//
// Secrets (wrangler secret put): DISCORD_TOKEN, the bot's token, used to post
// bug reports and the weekly posts. Vars (wrangler.toml): PUBLIC_KEY,
// GUILD_ID, the channel ids.

import { ANSWERS, LINKS } from "./answers.js";

const API = "https://discord.com/api/v10";
const REPO = "tarikbc/ZyperOS";
const LIME = 0xbef23c;

// Interaction and response types
const PING = 1, COMMAND = 2;
const PONG = 1, MESSAGE = 4;
const BOARD_NEW = "https://zyperos.com/board/new?kind=";
const EPHEMERAL = 1 << 6;

export default {
  async fetch(request, env) {
    if (request.method !== "POST") return new Response("Zyper is here.", { status: 200 });
    const body = await request.text();
    if (!(await verified(request, body, env.PUBLIC_KEY))) return new Response("bad signature", { status: 401 });
    const it = JSON.parse(body);
    if (it.type === PING) return json({ type: PONG });
    if (it.type === COMMAND) return command(it, env);
    return json({ type: MESSAGE, data: { content: "I don't know that one yet.", flags: EPHEMERAL } });
  },

  // Mondays: a fresh "What are you playing?" thread, and the onboarding
  // answers in #mod-log. One failing doesn't stop the other; both are reported
  async scheduled(event, env) {
    const jobs = await Promise.allSettled([playingThread(env), onboardingCounts(env)]);
    const failed = jobs.filter((j) => j.status === "rejected").map((j) => j.reason);
    if (failed.length) throw new AggregateError(failed, "weekly posts failed");
  },
};

async function playingThread(env) {
  const week = new Date().toISOString().slice(0, 10);
  const msg = await discord(env, "POST", `/channels/${env.PLAYING_CHANNEL}/messages`, {
    content: "What are you playing this week? Share the game, the system, your handheld, and a screenshot if you have one.",
  });
  await discord(env, "POST", `/channels/${env.PLAYING_CHANNEL}/messages/${msg.id}/threads`, {
    name: `What are you playing? Week of ${week}`, auto_archive_duration: 10080,
  });
}

// How many members hold each onboarding answer's role (the handheld, and the
// hidden "from: ..." roles of "How did you find ZyperOS?"), read from the
// server's own onboarding questions; the same numbers as discord/members.py.
// Listing the members needs the bot's Server Members Intent.
async function onboardingCounts(env) {
  const onboarding = await discord(env, "GET", `/guilds/${env.GUILD_ID}/onboarding`);
  const members = [];
  for (let after = "0"; ;) {
    const page = await discord(env, "GET", `/guilds/${env.GUILD_ID}/members?limit=1000&after=${after}`);
    members.push(...page);
    if (page.length < 1000) break;
    after = page.at(-1).user.id;
  }
  const people = members.filter((m) => !m.user.bot);
  const holds = (m, roleIds) => roleIds.some((r) => m.roles.includes(r));
  const lines = [`**Onboarding answers, ${new Date().toISOString().slice(0, 10)}** (${people.length} members)`];
  for (const p of onboarding.prompts) {
    lines.push("", `**${p.title}**`);
    for (const o of p.options) lines.push(`${o.title}: ${people.filter((m) => holds(m, o.role_ids)).length}`);
    const any = p.options.flatMap((o) => o.role_ids);
    lines.push(`None of these: ${people.filter((m) => !holds(m, any)).length}`);
  }
  await discord(env, "POST", `/channels/${env.MODLOG_CHANNEL}/messages`, {
    content: lines.join("\n"), allowed_mentions: { parse: [] },
  });
}

async function command(it, env) {
  const name = it.data.name;
  if (ANSWERS[name]) return embed(ANSWERS[name]);
  if (name === "links") return embed(LINKS);
  if (name === "version") return version();
  // Bugs and ideas live on the ZyperOS Board: post, vote, and follow it to the release
  if (name === "bug") return json({ type: MESSAGE, data: {
    content: "**Bugs and ideas live on the ZyperOS Board.** Post yours, vote for the ones you want, and follow each one to its release.",
    components: [{ type: 1, components: [{ type: 2, style: 5, label: "Report a bug", url: BOARD_NEW + "bug" }, { type: 2, style: 5, label: "Suggest an idea", url: BOARD_NEW + "idea" }] }],
    flags: EPHEMERAL } });
  return json({ type: MESSAGE, data: { content: "I don't know that one yet.", flags: EPHEMERAL } });
}

function embed(a) {
  return json({
    type: MESSAGE,
    data: {
      embeds: [{ title: a.title, description: a.text, color: LIME, url: a.url,
                 footer: { text: "Zyper · zyperos.com" } }],
      allowed_mentions: { parse: [] },
    },
  });
}

// The newest release, from GitHub, cached for ten minutes
async function version() {
  const cache = caches.default, key = new Request("https://zyper.cache/latest");
  let rel = await cache.match(key).then((r) => r && r.json());
  if (!rel) {
    const r = await fetch(`https://api.github.com/repos/${REPO}/releases/latest`,
                          { headers: { "User-Agent": "zyper-bot", Accept: "application/vnd.github+json" } });
    if (!r.ok) return embed({ title: "Latest release", text: "GitHub didn't answer just now.", url: LINKS.releases });
    const j = await r.json();
    rel = { tag: j.tag_name, name: j.name, url: j.html_url, at: j.published_at };
    await cache.put(key, new Response(JSON.stringify(rel), { headers: { "Cache-Control": "max-age=600" } }));
  }
  const day = Math.floor(Date.parse(rel.at) / 1000);
  return embed({
    title: rel.name || `ZyperOS ${rel.tag}`, url: rel.url,
    text: `The newest ZyperOS is **${rel.tag}**, out <t:${day}:R>.\n\n` +
          `On your handheld: **MENU > System Update** gets it over Wi-Fi, or **Update ZyperOS** on the File Transfer page over the USB cable.\n` +
          `New card: ZyperOS Installer, from ${rel.url}`,
  });
}

async function discord(env, method, path, body) {
  const r = await fetch(API + path, {
    method, body: body ? JSON.stringify(body) : undefined,
    headers: { Authorization: `Bot ${env.DISCORD_TOKEN}`, "Content-Type": "application/json",
               "User-Agent": "DiscordBot (https://zyperos.com, 1.0)" },
  });
  if (!r.ok) throw new Error(`${method} ${path}: ${r.status} ${await r.text()}`);
  return r.status === 204 ? null : r.json();
}

async function verified(request, body, publicKey) {
  const sig = request.headers.get("X-Signature-Ed25519"), ts = request.headers.get("X-Signature-Timestamp");
  if (!sig || !ts) return false;
  const hex = (s) => new Uint8Array(s.match(/../g).map((b) => parseInt(b, 16)));
  try {
    const key = await crypto.subtle.importKey("raw", hex(publicKey), { name: "Ed25519" }, false, ["verify"]);
    return await crypto.subtle.verify("Ed25519", key, hex(sig), new TextEncoder().encode(ts + body));
  } catch {
    return false;
  }
}

const json = (o) => new Response(JSON.stringify(o), { headers: { "Content-Type": "application/json" } });
