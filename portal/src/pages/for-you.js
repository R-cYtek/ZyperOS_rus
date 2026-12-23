// The "For you" lane at the top of the Control Room (src/for-you.js has its
// rows and their order): a row says who waits and since when, the question,
// where it is from and who asks; a press opens it to its facts and buttons.
// A row is a <details>, so it opens with no script, and one is open at a
// time (they share a name). ?row=<id> opens one from a link.
//
// Only what the Board itself decides is answered here, with the forms that
// do it on their own pages. The rest leads to its place: a session's question
// to its session, a pull request to GitHub.
import { html, raw } from "../http.js";
import { tr, tk } from "../i18n.js";
import { RANKS } from "../for-you.js";
import { draftBox, draftAct, draftWords, toolName } from "../mcp/drafts.js";
import { closeWords } from "../takedown.js";
import { span, GH, OFF, WAITS, ALARM, alarmSays } from "./control-room.js";

const TAG = { contributor: tk("Contributor"), line: tk("Holds the line") };
// What the page answers itself is level 1, what only its session may hear is
// level 3. A step on GitHub or on an alarm is no answer of this page
const KIND = { pull: { level: null, answer: "github" }, session: { level: 3, answer: "session" }, draft: { level: 1, answer: "page" },
  posts: { level: 1, answer: "review" }, close: { level: 1, answer: "page" }, alarm: { level: null, answer: "alarm" } };
// GitHub's name and the Board's are the same in every language
const from = kind => (kind === "pull" ? "GitHub" : kind === "session" ? tr("In a session") : kind === "alarm" ? tr("Alarm") : "Board");
// A session that waits with no question of its own: what the app shows there
const ASKS = { permission: tk("It asks for a permission."), form: tk("It waits for a form."), answer: tk("It waits for your answer.") };
const sessionName = s => s.title || s.folder || tr("No name");

// A row in words: who, question and its second line, who asks, facts as
// [label, value], a line above the buttons, and its links as [words, address]
function say(r, t) {
  switch (r.kind) {
    case "pull": return { who: r.author, q: tr("Pull request #{n} waits for: {list}", { n: r.pr, list: r.waits.map(w => tr(WAITS[w.what])).join(", ") }), sub: r.title,
      facts: r.waits.map(w => [tr(WAITS[w.what]), tr("waits {age}", { age: span(t - w.since) })]), links: [[tr("Open on GitHub"), `${GH}pull/${r.pr}`]] };
    case "session": { const s = r.session, title = sessionName(s);
      return { who: title, q: s.ask || tr(ASKS[s.why] || ASKS.answer), by: s.app,
        facts: [...(s.recap ? [[tr("Its last words"), s.recap]] : []), ...(s.answers.length ? [[tr("Answers it offers"), s.answers.join(" · ")]] : []),
          [tr("Can it wait?"), s.blocked ? tr("No, its work stops until you answer.") : tr("Yes, the session says so.")],
          ...(r.rank === 0 ? [[tr("Why it is high"), tr("Its branch is a contributor's pull request.")]] : r.rank === 1 ? [[tr("Why it is high"), tr("A merge train waits behind its job in the build queue.")]] : []),
          ...(s.branch ? [[tr("Branch"), s.branch]] : [])],
        note: s.app ? tr("Answer it in its session: {title}, in {app}.", { title, app: s.app }) : tr("Answer it in its session: {title}.", { title }),
        links: s.pr ? [[tr("Pull request #{n}", { n: s.pr }), `${GH}pull/${s.pr}`]] : [] }; }
    case "draft": { const b = r.box, d = b.drafts[0];
      return { who: b.id ? tr("Item #{n}", { n: b.id }) : tr("A new post"), q: b.drafts.map(draftAct).join(" · "), sub: b.id ? d.item_title || "" : "", by: [...new Set(b.drafts.map(x => toolName(x.client)))].join(", "),
        facts: b.drafts.flatMap(x => [[draftAct(x), draftWords(x)], ...(x.why ? [[tr("Why"), x.why]] : []), ...(x.result ? [[tr("Last try"), x.result]] : [])]), links: b.id ? [[tr("Open the item"), `/board/${b.id}`]] : [] }; }
    case "posts": return { who: tr("{n} new posts", { n: r.n }), q: tr("Review the posts that ZyperBot could not decide"), by: "ZyperBot", facts: [], note: tr("In To review, each post has its own buttons."), links: [[tr("Open To review"), "/board/inbox"]] };
    case "close": { const c = r.ask;
      return { who: c.name || tr("The reporter"), q: tr("Asks to close #{id}", { id: c.id }), sub: c.title, facts: [[tr("Why"), tr(closeWords(c, c.close_ask))], ...(c.close_ask_note ? [[tr("Note"), c.close_ask_note]] : [])],
        note: tr("Others share it, so a maintainer decides."), links: [[tr("Open the item"), `/board/${c.id}`]] }; }
    case "alarm": return { who: tr(ALARM[r.alarm.key]), q: r.says[0].toUpperCase() + r.says.slice(1), by: r.by, facts: [[tr("The alarm now"), alarmSays(r.alarm, t) || tr("It is on.")]], links: [[tr("Open the alarm"), `#al-${r.alarm.key}`]] };
  }
}

// The buttons that answer here, then the links. The first link is the row's
// main button when nothing answers here
function answers(r, w) {
  if (r.kind === "draft") return html`${draftBox(r.box, { lane: true })}<div class="fya">${w.links.map(([l, href]) => html`<a class="fyl" href="${href}">${l}</a>`)}</div>`;
  const close = (decide, words, pri) => html`<form method="post" action="${`/board/${r.ask.id}/close-ask`}"><input type="hidden" name="back" value="control-room"><input type="hidden" name="decide" value="${decide}"><button class="${pri ? "btn pri" : "btn"}">${words}</button></form>`;
  const here = r.kind === "close", main = !here && r.kind !== "session";
  return html`<div class="fya">${here ? html`${close("close", tr("Close it"), true)}${close("keep", tr("Keep it open"))}` : ""}${w.links.map(([l, href]) => html`<a class="${main ? "btn pri" : "fyl"}" href="${href}">${l}</a>`)}</div>`;
}
function row(r, t, asked) {
  const w = say(r, t), rank = RANKS[r.rank], k = KIND[r.kind];
  // A draft's own form shows its words, once, in their edit box
  const facts = r.kind === "draft" ? [] : w.facts;
  return html`<details class="${`fy k-${r.kind}`}" name="for-you" id="${`fy-${r.id}`}"${asked === r.id ? raw(" open") : ""}><summary><span class="who">${w.who}<small>${tr("waits {age}", { age: span(t - r.since) })}</small></span><span class="q">${w.q}${w.sub ? html`<small>${w.sub}</small>` : ""}</span>
<span class="fyt">${TAG[rank] ? html`<span class="${`tg ${rank}`}">${tr(TAG[rank])}</span>` : ""}<span class="tg">${from(r.kind)}</span>${w.by ? html`<span class="by">${tr("from {name}", { name: w.by })}</span>` : ""}</span></summary>
<div class="fyb">${facts.length ? html`<dl class="facts">${facts.map(([a, b]) => html`<div><dt>${a}</dt><dd>${b}</dd></div>`)}</dl>` : ""}${w.note ? html`<p class="${k.level === 3 ? "lv" : "fyn"}">${w.note}</p>` : ""}${answers(r, w)}</div></details>`;
}
// What the lane cannot know now, so that "nothing waits" is never said for a
// source that gave nothing: GitHub, and this maintainer's own silent machines
function gaps(room, me) {
  return [...(room.sources.github ? [] : [tr(OFF.prs)]), ...room.machines.filter(m => m.person_id === me && m.silent).map(m => tr("{name} is silent, so its sessions are not here.", { name: m.name }))];
}
export function lane(room, me, asked) {
  const rows = room.forYou, n = rows.length, missing = gaps(room, me);
  return html`<section class="foryou" id="for-you"><div class="fyh"><h2>${tr("For you")} <span class="${n ? "cnt some" : "cnt"}">${n}</span></h2><p>${n ? tr("Each one waits for your answer. Contributors come first.") : missing.length ? "" : tr("Nothing waits for you.")}${missing.map(x => html` <span class="gap">${x}</span>`)}</p></div>
${rows.map(r => row(r, room.now, asked))}</section>`;
}

// The same rows as data, for the MCP's control_room
export const laneWords = room => room.forYou.map(r => {
  const w = say(r, room.now), k = KIND[r.kind], s = r.session;
  return { id: r.id, kind: r.kind, rank: RANKS[r.rank], since: new Date(r.since).toISOString(), who: w.who, question: w.q, ...(w.sub ? { about: w.sub } : {}), from: w.by || null, level: k.level, answered_in: k.answer,
    facts: w.facts.map(([label, value]) => ({ label, value })), url: `/board/control-room?row=${r.id}`,
    ...(r.pr ? { pr: r.pr } : {}), ...(r.box ? { item: r.box.id || null, drafts: r.box.drafts.map(d => d.id) } : {}), ...(r.ask ? { item: r.ask.id } : {}), ...(r.n ? { posts: r.n } : {}), ...(r.alarm ? { alarm: r.alarm.key } : {}),
    ...(s ? { session: s.host || s.session, answers: s.answers, blocked: s.blocked } : {}) };
});
