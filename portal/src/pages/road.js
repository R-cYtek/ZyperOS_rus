// The next test version's road, as everyone sees it (src/road.js has the facts):
// the top of the version's page, its items by their state, and the card on the Board's first page.
import { html, raw } from "../http.js";
import { px } from "./pixel.js";
import { zyperSide } from "./zyper.js";
import { row } from "./parts.js";
import { dayTag, timeTag } from "../when.js";
import { tr, tk } from "../i18n.js";
import { ROAD, STATES, stateOf } from "../road.js";

const PULL = "https://github.com/tarikbc/ZyperOS/pull/";
// Each step's name, and a short one where there is little room
const STEP = { work: [tk("Work")], main: [tk("Checks")], build: [tk("Build")], hands: [tk("Testing on handhelds"), tk("Handhelds")], release: [tk("Release")] };
const STATE = { ready: tk("Ready to test"), done: tk("Done, in the next test version"), work: tk("In progress"), reporter: tk("Waiting for an answer"), none: tk("Not started") };
const SAYS = { work: tk("We are working on it."), main: tk("The work for this test version is done. Now we check all of it together."), build: tk("The work for this test version is done and checked. Now we build it for each handheld."),
  hands: tk("It is built. Now we play it on real handhelds."), release: tk("It ran on the handhelds. The release is next.") };

const steps = r => { const here = ROAD.indexOf(r.at);
  return html`<ol class="rdway">${ROAD.map((s, i) => { const on = r.out || i < here, at = !r.out && i === here, dog = i === here;
    return html`<li class="${on ? "on" : at ? "at" : ""}"${dog ? raw(' aria-current="step"') : ""}>${dog ? zyperSide("stand") : ""}<i>${on ? px("check") : i + 1}</i><b>${STEP[s][1] ? html`<span class="lg">${tr(STEP[s][0])}</span><span class="sh">${tr(STEP[s][1])}</span>` : tr(STEP[s][0])}</b><small>${on ? tr("Done") : at ? tr("Now") : ""}</small></li>`; })}</ol>`; };
const kicker = r => (r.out ? tr("The newest test version") : tr("The next test version"));
const count = (done, total) => html`<p class="rdbig">${tr("{done} of {total} are done", { done: html`<b>${done}</b>`, total })}</p>`;
const bar = n => html`<div class="rdbar" aria-hidden="true">${STATES.filter(s => n[s]).map(s => html`<i class="${"s-" + s}" style="flex-grow:${n[s]}"></i>`)}</div>`;
const legend = n => html`<ul class="rdkeys">${STATES.map(s => html`<li><a href="#${s}"><i class="${"s-" + s}"></i><b>${n[s]}</b> <span>${tr(STATE[s])}</span></a></li>`)}</ul>`;

// ---- what is still open. An item that waits for a try on the newest version is
// one that a player with that handheld can help with: one row for each
// handheld, two at most, then the most voted one that is in work
function open(rows) {
  const by = s => rows.filter(r => r.state === s), seen = new Set(), help = by("reporter").filter(r => String(r.asked).split(",").includes("retry") && !seen.has(r.handheld) && seen.add(r.handheld)).slice(0, 2), list = [...help, ...by("work").slice(0, 3 - help.length)];
  if (!list.length) return "";
  const one = r => (r.handheld && !["Every handheld", "Another handheld"].includes(r.handheld) ? tr("Can you test this on your {handheld}?", { handheld: r.handheld }) : tr("Can you test this?"));
  return html`<div class="rdhold"><h2>${tr("Still open")}</h2><ul>${list.map(r => html`<li><a class="rdt" href="/board/${r.id}">${r.title}</a>${r.state === "reporter" ? html`<a class="rdask" href="/board/${r.id}">${one(r)}</a>` : html`<small>${tr("In progress")}</small>`}</li>`)}</ul></div>`;
}

// ---- lately
function lately(r, rows) {
  const at = new Map(rows.map(x => [x.id, x])), lines = r.lately.map(n => {
    if (n.v) return { at: n.at, a: html`<b>${tr("{v} is out", { v: n.v })}</b>`, more: tr("A new test version") };
    const items = n.ids.map(id => at.get(id)).filter(Boolean), by = n.by ? html` · <a href="${PULL}${n.pr}">${tr("by {name}", { name: n.by })}</a>` : "";
    if (items.length) return { at: n.at, a: html`<a class="rdt" href="/board/${items[0].id}">${items[0].title}</a>`, more: html`${tr("Done")}${items.length > 1 ? html` · ${tr("and {n} more", { n: items.length - 1 })}` : ""}${by}` };
    return n.by ? { at: n.at, a: html`<a class="rdt" href="${PULL}${n.pr}">${n.title}</a>`, more: html`${tr("Merged")}${by}` } : null;
  }).filter(Boolean).slice(0, 5);
  return html`<section class="rdnews"><h2>${tr("Lately")}</h2>${lines.length ? html`<ul>${lines.map(l => html`<li><span>${dayTag(l.at)}</span><div>${l.a}<small>${l.more}</small></div></li>`)}</ul>` : html`<p class="rdnone">${tr("Nothing here right now.")}</p>`}</section>`;
}

// ---- the version's page. maybe: a maintainer's own list of the items to
// check, with no tick set, as each tick tells the people who follow the item
const SHOW = 6;
// Every item here is for this version, so a row does not say it again
const line = x => row({ ...x, planned_for: null });
export function versionRoad(r, all, { maybe = [], rc = "" } = {}) {
  const rows = all.filter(x => x.status !== "new").map(x => ({ ...x, state: stateOf(x) })), fresh = all.filter(x => x.status === "new"), n = Object.fromEntries(STATES.map(s => [s, rows.filter(x => x.state === s).length]));
  const group = (id, name, key, l) => (l.length ? html`<section class="vgroup" id="${id}"><h2>${key}${name} <span class="n">${l.length}</span></h2><ol class="rows">${l.slice(0, SHOW).map(line)}</ol>${l.length > SHOW ? html`<details class="vmore"><summary>${tr("{n} more", { n: l.length - SHOW })}</summary><ol class="rows">${l.slice(SHOW).map(line)}</ol></details>` : ""}</section>` : "");
  return html`<div class="rd"><section class="${"rdcard " + r.at}"><p class="k">${kicker(r)}</p><h1>${r.v} <span class="${"chip " + (r.out ? "ready" : "progress")}">${r.out ? tr("Ready to test") : tr("In progress")}</span></h1>
<p class="rdsay">${r.out ? tr("It is out. Try it and tell us how it runs.") : tr(SAYS[r.at])}</p>${steps(r)}${r.heard ? html`<p class="rdold">${tr("The last news is from {when}.", { when: timeTag(r.heard) })}</p>` : ""}${open(rows)}</section>${lately(r, rows)}
<section class="rditems"><h2>${tr("Planned for {v}", { v: r.version })} <span>${tr("Plans can change before the release.")}</span></h2>${count(n.ready + n.done, rows.length)}${bar(n)}${legend(n)}</section></div>
${maybe.length ? html`<form class="vmay" id="maybe"><h2>${maybe.length} to check</h2><p>Some work for them is in ${rc}. Tick the ones that are done. The people who follow them get a message. Only maintainers see this list.</p><ul>${maybe.map(x => html`<li><label><input type="checkbox"><span>${x.title}</span></label><a href="/board/${x.id}">#${x.id}</a></li>`)}</ul><button class="btn" type="button" disabled>Mark as ready to test</button></form>` : ""}
<div class="vtwo">${STATES.map(s => group(s, tr(STATE[s]), html`<i class="${"key s-" + s}" aria-hidden="true"></i>`, rows.filter(x => x.state === s)))}${group("new", tr("New"), "", fresh)}</div>`;
}

// ---- the card on the Board's first page: the whole of it opens the version's page
export const roadCard = r => html`<a class="rdhome" href="/board/v/${r.version}"><span class="rdv"><span class="k">${kicker(r)}</span><b>${r.v}</b></span>${steps(r)}<span class="rdn"><span class="k">${tr("Planned for {v}", { v: r.version })}</span>${count(r.done, r.total)}<span class="rdgo">${tr("See what is new")} ›</span></span></a>`;
