// The catalog's webhook (POST /board/hooks/apps): the repository APPS_REPO
// tells the Board that a pull request opened, got a commit, closed or
// merged, that the status `checks` was set on a commit, and that its
// publish run ended. Signed with a secret of its own (APPS_WEBHOOK_SECRET),
// checked as the firmware repository's is (src/github.js).
//
// A delivery only says where to look. What is kept from it is a number, a
// commit and an account's number, each held to its form; a pull request's
// title and text are never read, and everything a decision rests on is
// asked of GitHub by the Board itself (src/apps.js).
import { json } from "./http.js";
import { now } from "./db.js";
import { signed } from "./github.js";
import { notFound } from "./pages/layout.js";
import { appsOn, pullSeen, pullClosed, checksSeen, publishEnded } from "./apps.js";
import { repoOf, BRANCH, CHECKS } from "./apps-github.js";

const SHA = /^[0-9a-f]{40}$/;

async function onPull(env, ctx, p) {
  const pr = p.pull_request;
  if (!pr || !pr.base || pr.base.ref !== BRANCH || !pr.head || !pr.user) return;
  const number = Number(pr.number), head = String(pr.head.sha || "");
  const author = { id: String(pr.user.id), login: String(pr.user.login || "").slice(0, 60) };
  if (!Number.isInteger(number) || number < 1 || !SHA.test(head) || !/^\d{1,20}$/.test(author.id)) return;
  if (["opened", "reopened", "synchronize"].includes(p.action)) return pullSeen(env, ctx, { number, head, author });
  if (p.action === "closed") return pullClosed(env, ctx, { number, head, merged: pr.merged === true, mergeSha: SHA.test(pr.merge_commit_sha || "") ? pr.merge_commit_sha : null, mergedAt: Date.parse(pr.merged_at || "") || null });
}

export async function appsHook(req, env, ctx) {
  if (!appsOn(env)) return notFound();
  const body = await req.text();
  if (!(await signed(req, env.APPS_WEBHOOK_SECRET, body))) return json({ error: "bad signature" }, 401);
  const id = req.headers.get("X-GitHub-Delivery") || "";
  const fresh = await env.DB.prepare("INSERT OR IGNORE INTO webhook_deliveries (id, received_at) VALUES (?, ?)").bind(id, now()).run();
  if (!fresh.meta.changes) return json({ ok: true, seen: true });
  try {
    const ev = req.headers.get("X-GitHub-Event"), p = JSON.parse(body || "{}");
    // Another repository's delivery, sent here with the right secret, is not the catalog's
    if (!p || !p.repository || String(p.repository.full_name || "").toLowerCase() !== repoOf(env).toLowerCase()) return json({ ok: true, skipped: true });
    if (ev === "pull_request") await onPull(env, ctx, p);
    // The status the catalog sets from main: who set it and what it says are read from GitHub, not from here
    if (ev === "status" && p.context === CHECKS && SHA.test(String(p.sha || ""))) await checksSeen(env, ctx, { head: p.sha });
    const w = ev === "workflow_run" && p.action === "completed" ? p.workflow_run : null;
    if (w && w.path === ".github/workflows/publish.yml" && w.head_branch === BRANCH && ["push", "workflow_dispatch"].includes(w.event) && ["success", "failure", "timed_out"].includes(w.conclusion))
      await publishEnded(env, ctx, { ok: w.conclusion === "success", at: Date.parse(w.created_at || "") || now() });
  } catch (e) {
    // Not done: free the delivery so GitHub's Redeliver can bring it back
    console.error("apps webhook", req.headers.get("X-GitHub-Event"), e && e.message || e);
    await env.DB.prepare("DELETE FROM webhook_deliveries WHERE id = ?").bind(id).run();
    return json({ error: "Not done. Redeliver it from GitHub." }, 500);
  }
  return json({ ok: true });
}
