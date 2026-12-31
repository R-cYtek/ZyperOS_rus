// The catalog on GitHub (the repository APPS_REPO), as the Board talks to it:
// it asks what a pull request is and reads the report of its checks, sets
// the status board/decision, merges what it approved, and writes stops.txt,
// left.txt and an entry's board line on main.
//
// Two rights, never one token for both. Reading (a pull request, its files,
// a commit's statuses, a run's artifacts, a file) and writing (a commit's status, a merge, a
// file on main). Each comes from the Board's GitHub App on that one repository
// (APPS_APP_ID, APPS_APP_INSTALLATION, the secret APPS_APP_KEY), as a token
// made for the call with only the rights it needs, or from a fine-grained
// token of its own (APPS_READ_TOKEN, APPS_WRITE_TOKEN). The ruleset takes
// board/decision from the App alone, so the tokens are for a try-out.
//
// Everything GitHub answers is someone else's text: each value is held to
// its form before it is kept, and no address is taken from an answer except
// an artifact's download, which is fetched without the token.
import { unzipFile } from "./apps-zip.js";

export const STATUS = "board/decision";
export const BRANCH = "main";
export const repoOf = env => String(env.APPS_REPO || "tarikbc/ZyperOS-Apps");
// Receiving a pull request does not enable publication.
export const publishOn = env => env?.APPS === "on" && env.APPS_PUBLISH === "on";
const API = "https://api.github.com";
const TIMEOUT = 10000;
// A run's artifact holds the report and three pictures; the report is small
const ARTIFACT_MAX = 32 << 20, REPORT_MAX = 256 << 10, FILE_MAX = 1 << 20;

// again: GitHub did not answer (a 5xx, a limit) or the Board's own right is
// not set up, so the same call later may be answered
export class CatalogError extends Error {
  constructor(message, status = 0) { super(message); this.again = status >= 500 || status === 429 || status === 403; }
}

const b64url = bytes => btoa(String.fromCharCode(...new Uint8Array(bytes))).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
const utf8 = s => new TextEncoder().encode(s);
const toB64 = text => { let s = ""; for (const b of utf8(text)) s += String.fromCharCode(b); return btoa(s); };
const fromB64 = b64 => new TextDecoder("utf-8", { fatal: true }).decode(Uint8Array.from(atob(String(b64).replace(/\s+/g, "")), c => c.charCodeAt(0)));

// The App's own proof: a JWT signed with its key, good for 9 minutes
async function appProof(env) {
  const pem = String(env.APPS_APP_KEY || "");
  const der = Uint8Array.from(atob(pem.replace(/-----[A-Z ]+-----/g, "").replace(/\s+/g, "")), c => c.charCodeAt(0));
  let key;
  try { key = await crypto.subtle.importKey("pkcs8", der, { name: "RSASSA-PKCS1-v1_5", hash: "SHA-256" }, false, ["sign"]); }
  catch { throw new CatalogError("APPS_APP_KEY is not a PKCS#8 key (openssl pkcs8 -topk8 -nocrypt makes one from the file GitHub gives)", 500); }
  const t = Math.floor(Date.now() / 1000);
  const head = b64url(utf8(JSON.stringify({ alg: "RS256", typ: "JWT" }))), body = b64url(utf8(JSON.stringify({ iat: t - 60, exp: t + 540, iss: String(env.APPS_APP_ID) })));
  return `${head}.${body}.${b64url(await crypto.subtle.sign("RSASSA-PKCS1-v1_5", key, utf8(`${head}.${body}`)))}`;
}
// That proof, then a token of its installation on the catalog alone, with
// these rights and no more
async function appToken(env, permissions) {
  const jwt = await appProof(env);
  const r = await fetch(`${API}/app/installations/${Number(env.APPS_APP_INSTALLATION)}/access_tokens`, { method: "POST", signal: AbortSignal.timeout(TIMEOUT),
    headers: { Authorization: "Bearer " + jwt, Accept: "application/vnd.github+json", "User-Agent": "zyper-board", "content-type": "application/json" },
    body: JSON.stringify({ repositories: [repoOf(env).split("/")[1]], permissions }) });
  const j = r.ok ? await r.json().catch(() => null) : null;
  if (!j || typeof j.token !== "string") throw new CatalogError(`GitHub gave the Board's App no token (${r.status})`, 500);
  return j.token;
}
const READ = { actions: "read", contents: "read", pull_requests: "read", statuses: "read", metadata: "read" };
const viaApp = env => !!(env.APPS_APP_ID && env.APPS_APP_INSTALLATION && env.APPS_APP_KEY);

// Is the App's key the right one, for this App and this installation, and
// does a token of it reach the catalog and nothing else? Asked of GitHub by
// reading alone: the installation by the App's own proof, then the
// repositories a read-only token sees. For a maintainer before the setting
// is on (POST /board/admin/apps-key, src/index.js), so that a wrong key, a
// wrong id or an installation on another repository shows there and not at
// the first approval. It says an account's and a repository's name and the
// rights; never the key, the proof or a token.
export async function appCheck(env) {
  if (!viaApp(env)) return { ok: false, why: "APPS_APP_ID, APPS_APP_INSTALLATION or the secret APPS_APP_KEY is not set" };
  const head = t => ({ Authorization: "Bearer " + t, Accept: "application/vnd.github+json", "User-Agent": "zyper-board", "X-GitHub-Api-Version": "2022-11-28" });
  try {
    const r = await fetch(`${API}/app/installations/${Number(env.APPS_APP_INSTALLATION)}`, { signal: AbortSignal.timeout(TIMEOUT), headers: head(await appProof(env)) });
    const j = r.ok ? await r.json().catch(() => null) : null;
    if (!j) return { ok: false, why: `GitHub does not know this installation by this App's key (${r.status}): the key, APPS_APP_ID or APPS_APP_INSTALLATION is another's` };
    const rr = await fetch(`${API}/installation/repositories?per_page=10`, { signal: AbortSignal.timeout(TIMEOUT), headers: head(await appToken(env, READ)) });
    const jj = rr.ok ? await rr.json().catch(() => null) : null;
    const repositories = jj && Array.isArray(jj.repositories) ? jj.repositories.map(x => String(x.full_name || "")).slice(0, 10) : [];
    const only = repositories.length === 1 && repositories[0].toLowerCase() === repoOf(env).toLowerCase();
    return { ok: only, ...(only ? {} : { why: `a token of the installation reaches ${repositories.length ? repositories.join(", ") : "no repository"}, and the catalog is ${repoOf(env)}` }),
      app: String(j.app_slug || ""), account: String(j.account && j.account.login || ""), selection: String(j.repository_selection || ""), repositories, permissions: j.permissions || {} };
  } catch (e) {
    return { ok: false, why: String(e && e.message || e).slice(0, 200) };
  }
}
// The catalog can be read, and written
export const canRead = env => viaApp(env) || !!env.APPS_READ_TOKEN;
export const canWrite = env => viaApp(env) || !!env.APPS_WRITE_TOKEN;
async function token(env, permissions) {
  const write = permissions !== READ;
  if (viaApp(env)) return appToken(env, permissions);
  const t = write ? env.APPS_WRITE_TOKEN : env.APPS_READ_TOKEN;
  if (!t) throw new CatalogError(write ? "The Board has no right to write to the catalog (README.md, Apps)" : "The Board has no right to read the catalog (README.md, Apps)", 500);
  return t;
}

async function gh(env, tok, path, init = {}) {
  const r = await fetch(`${API}/repos/${repoOf(env)}${path}`, { signal: AbortSignal.timeout(TIMEOUT), redirect: "manual", ...init,
    headers: { Authorization: "Bearer " + tok, Accept: "application/vnd.github+json", "User-Agent": "zyper-board", "X-GitHub-Api-Version": "2022-11-28", ...(init.body ? { "content-type": "application/json" } : {}) } });
  return r;
}
async function getJson(env, tok, path) {
  const r = await gh(env, tok, path);
  if (!r.ok) throw new CatalogError(`GitHub: ${r.status} for ${path.split("?")[0]}`, r.status);
  try { return await r.json(); } catch { throw new CatalogError(`GitHub's answer for ${path.split("?")[0]} is not JSON`); }
}

const SHA = /^[0-9a-f]{40}$/;
const ENTRY = /^apps\/([a-z][a-z0-9-]{2,31})\/app\.txt$/;

// What a pull request is, as GitHub says now: open or not, its last commit,
// who sent it, and the one entry it changes. Its title and its text are
// never read. kind: app (one entry added or changed), leave (one entry
// removed), or other, which the Board decides nothing on: the catalog's
// own files, more than one file, a list GitHub did not give whole (the
// pull request's own count of changed files must be the number listed, and
// under 3000, where GitHub stops listing), or a file changed in a way this
// does not know. A field that is not there is an answer that cannot be
// read: it throws, and nothing is decided
export async function pullFacts(env, number) {
  const tok = await token(env, READ);
  const p = await getJson(env, tok, `/pulls/${Number(number)}`);
  const files = await getJson(env, tok, `/pulls/${Number(number)}/files?per_page=100`);
  const head = p && p.head && String(p.head.sha || "");
  if (!p || !SHA.test(head) || !p.base || !p.base.repo || typeof p.base.ref !== "string" || !p.user || !/^\d{1,20}$/.test(String(p.user.id)) || typeof p.state !== "string"
    || !Number.isInteger(p.changed_files) || !Array.isArray(files)) throw new CatalogError("GitHub's answer is not a pull request and its files");
  let kind = "other", id = null;
  if (p.changed_files === files.length && p.changed_files < 3000 && files.length === 1 && files[0] && typeof files[0].filename === "string") {
    const m = files[0].filename.match(ENTRY);
    if (m && ["added", "modified"].includes(files[0].status)) { kind = "app"; id = m[1]; }
    if (m && files[0].status === "removed") { kind = "leave"; id = m[1]; }
  }
  return { number: Number(p.number), open: p.state === "open", merged: p.merged === true, head, kind, id,
    base: p.base.ref === BRANCH && String(p.base.repo.full_name || "").toLowerCase() === repoOf(env).toLowerCase(),
    author: { id: String(p.user.id), login: String(p.user.login || "").slice(0, 60) } };
}

// The status `checks` of a commit, as GitHub has it now: the newest commit
// status of that name (the statuses API). Never a check run: every job of
// every workflow makes one, a pull request can bring a workflow with a job
// named `checks`, and that must not count. The catalog sets the status from
// main's own workflow (its tools/verdict), so it counts only when GitHub
// Actions' own account made it; its link names the run whose report is read.
// null when the commit has no such status
export const CHECKS = "checks", ACTIONS_BOT = "github-actions[bot]";
export async function checksStatus(env, sha) {
  if (!SHA.test(sha)) throw new CatalogError("Not a commit");
  const list = await getJson(env, await token(env, READ), `/commits/${sha}/statuses?per_page=100`);
  if (!Array.isArray(list)) throw new CatalogError("GitHub's answer is not a list of statuses");
  // Newest first, as GitHub lists them
  const st = list.find(x => x && x.context === CHECKS);
  if (!st) return null;
  const by = st.creator || {};
  const run = String(st.target_url || "").match(/^https:\/\/github\.com\/([\w.-]+\/[\w.-]+)\/actions\/runs\/(\d{1,18})(?:[/?#]|$)/);
  // GitHub Actions' own account, by its number too (APPS_ACTIONS_BOT_ID, read
  // from GitHub at the deploy): with none set, no status is main's own
  const id = String(env.APPS_ACTIONS_BOT_ID || "");
  return { state: String(st.state || ""), mainOwn: /^\d{1,20}$/.test(id) && String(by.id) === id && by.login === ACTIONS_BOT && by.type === "Bot",
    run: run && run[1].toLowerCase() === repoOf(env).toLowerCase() ? Number(run[2]) : null };
}
// The checks said yes: a commit status, green, from main's own workflow
export const checksGreen = c => !!c && c.mainOwn === true && c.state === "success";

// A run of the catalog's workflows, as GitHub has it: the pull request's
// checks (pr.yml) for that commit, ended well
export async function runIsChecksOf(env, runId, sha) {
  const r = await getJson(env, await token(env, READ), `/actions/runs/${Number(runId)}`);
  return !!r && r.head_sha === sha && r.event === "pull_request" && r.path === ".github/workflows/pr.yml" && r.status === "completed" && r.conclusion === "success";
}

// A file of the catalog at a commit or on main: its text and its blob's
// sha, or null when it is not there
export async function readFile(env, path, ref = BRANCH, tok = null) {
  const r = await gh(env, tok || await token(env, READ), `/contents/${path}?ref=${encodeURIComponent(ref)}`);
  if (r.status === 404) return null;
  if (!r.ok) throw new CatalogError(`GitHub: ${r.status} for ${path}`, r.status);
  const j = await r.json();
  if (!j || j.type !== "file" || typeof j.content !== "string" || !(Number(j.size) <= FILE_MAX)) throw new CatalogError(`${path} is not a small text file`);
  let text;
  try { text = fromB64(j.content); } catch { throw new CatalogError(`${path} is not UTF-8 text`); }
  return { text, sha: String(j.sha) };
}

// The report of a run of the checks: the file report.json of its artifact
// report-<id>, as bytes of text. The artifact's address is asked with the
// token; the download itself goes to another host, without it
export async function runReport(env, runId, id) {
  const tok = await token(env, READ);
  const list = await getJson(env, tok, `/actions/runs/${Number(runId)}/artifacts?per_page=100`);
  const a = (Array.isArray(list && list.artifacts) ? list.artifacts : []).find(x => x && x.name === `report-${id}` && !x.expired);
  if (!a) throw new CatalogError(`The run left no report-${id}`);
  if (!(Number(a.size_in_bytes) <= ARTIFACT_MAX)) throw new CatalogError("The run's report is larger than a report can be");
  const r = await gh(env, tok, `/actions/artifacts/${Number(a.id)}/zip`);
  const to = r.status === 302 ? r.headers.get("location") : null;
  if (!to || !/^https:\/\//.test(to)) throw new CatalogError(`GitHub: ${r.status} for the report's download`, r.status);
  const file = await fetch(to, { signal: AbortSignal.timeout(TIMEOUT * 2) });
  if (!file.ok) throw new CatalogError(`The report's download: ${file.status}`, file.status);
  const zip = new Uint8Array(await file.arrayBuffer());
  if (zip.length > ARTIFACT_MAX) throw new CatalogError("The run's report is larger than a report can be");
  const bytes = await unzipFile(zip, "report.json", REPORT_MAX);
  if (!bytes) throw new CatalogError("The run's artifact has no report.json");
  return { text: new TextDecoder().decode(bytes), artifact: Number(a.id) };
}

// What changed in a source on GitHub between two commits, as numbers and
// file names: ZyperBot's summary of a new version. A fine-grained token and
// an App's token both read a public repository. null when GitHub did not
// answer, or the source is kept elsewhere
export async function sourceDiff(env, source, from, to) {
  const m = String(source || "").match(/^https:\/\/github\.com\/([\w.-]{1,100})\/([\w.-]{1,100}?)(?:\.git)?\/?$/);
  if (!m || !from || !to || from === to) return null;
  try {
    const r = await fetch(`${API}/repos/${m[1]}/${m[2]}/compare/${from}...${to}?per_page=100`, { signal: AbortSignal.timeout(TIMEOUT), redirect: "manual",
      headers: { Authorization: "Bearer " + await token(env, READ), Accept: "application/vnd.github+json", "User-Agent": "zyper-board" } });
    if (!r.ok) return null;
    const j = await r.json();
    const files = Array.isArray(j.files) ? j.files : [];
    return { commits: Number(j.total_commits) || 0, files: files.length, added: files.reduce((n, f) => n + (Number(f.additions) || 0), 0), removed: files.reduce((n, f) => n + (Number(f.deletions) || 0), 0),
      names: files.slice(0, 60).map(f => String(f.filename || "").replace(/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/g, "?").slice(0, 120)) };
  } catch { return null; }
}

// The catalog's open pull requests to main, the 50 last changed: each one's
// number, last commit and sender, for a delivery that never came
// (apps.js sweep). whole: the list is all of them
export async function openPulls(env) {
  const rows = await getJson(env, await token(env, READ), `/pulls?state=open&base=${BRANCH}&sort=updated&direction=desc&per_page=50`);
  if (!Array.isArray(rows)) throw new CatalogError("GitHub's answer is not a list of pull requests");
  const list = [];
  for (const p of rows) {
    const head = p && p.head && String(p.head.sha || ""), id = p && p.user && String(p.user.id);
    if (Number.isInteger(p && p.number) && SHA.test(head) && /^\d{1,20}$/.test(id || "")) list.push({ number: p.number, head, author: { id, login: String(p.user.login || "").slice(0, 60) } });
  }
  return { list, whole: rows.length < 50 && rows.length === list.length };
}
// How a pull request ended: open still, merged (the commit on main, and when), or closed, and at which commit of its own
export async function pullEnd(env, number) {
  const p = await getJson(env, await token(env, READ), `/pulls/${Number(number)}`);
  if (!p || typeof p.state !== "string" || typeof p.merged !== "boolean") throw new CatalogError("GitHub's answer is not a pull request");
  return { open: p.state === "open", merged: p.merged, head: String((p.head && p.head.sha) || ""), mergeSha: SHA.test(p.merge_commit_sha || "") ? p.merge_commit_sha : null, mergedAt: Date.parse(p.merged_at || "") || null };
}
// The catalog's last publish run that ended, on main: whether it ended well, and when it began. null for none
export async function lastPublish(env) {
  const j = await getJson(env, await token(env, READ), `/actions/workflows/publish.yml/runs?branch=${BRANCH}&status=completed&per_page=1`);
  const w = j && Array.isArray(j.workflow_runs) ? j.workflow_runs[0] : null;
  const at = w ? Date.parse(w.created_at || "") : NaN;
  return w && ["success", "failure", "timed_out"].includes(w.conclusion) && Number.isFinite(at) ? { ok: w.conclusion === "success", at } : null;
}

// The public release's build inventory: id, build, source commit, pack
// digest and minimum API. No account or installation grant travels with it.
export async function publishedBuilds(env) {
  const url = `https://github.com/${repoOf(env)}/releases/latest/download/built.txt`;
  const response = await fetch(url, { signal: AbortSignal.timeout(TIMEOUT) });
  if (!response.ok) throw new CatalogError("No published build inventory", response.status);
  if (Number(response.headers.get("content-length")) > FILE_MAX) throw new CatalogError("Build inventory too large");
  const decoder = new TextDecoder("utf-8", { fatal: true });
  let bytes = 0, text = "";
  for await (const chunk of response.body) {
    bytes += chunk.byteLength;
    if (bytes > FILE_MAX) throw new CatalogError("Build inventory too large");
    text += decoder.decode(chunk, { stream: true });
  }
  const rows = new Set();
  for (const line of (text + decoder.decode()).split(/\r?\n/)) {
    if (!line || line.startsWith("#")) continue;
    if (!/^[a-z][a-z0-9-]{2,31} [1-9]\d* (?:[a-f0-9]{40}|[a-f0-9]{64}) [a-f0-9]{64} [1-9]\d{0,2}$/.test(line))
      throw new CatalogError("Unreadable build inventory");
    rows.add(line);
  }
  return rows;
}

// The merge of a pull request the Board approved: by squash, and only when
// its last commit is still `sha` (GitHub refuses a pull request that moved).
// The commit on main carries `title` and no word of the pull request's.
// Returns the commit's sha; throws with what GitHub said when it does not merge
export async function mergePull(env, number, sha, title, guard) {
  if (!publishOn(env) || !guard) throw new CatalogError("No merge decision");
  if (!SHA.test(sha)) throw new CatalogError("Not a commit");
  const tok = await token(env, { contents: "write", pull_requests: "write", metadata: "read" });
  if (!(await guard())) throw new CatalogError("The decision changed");
  const r = await gh(env, tok, `/pulls/${Number(number)}/merge`, { method: "PUT", body: JSON.stringify({ merge_method: "squash", sha, commit_title: String(title).slice(0, 200), commit_message: "" }) });
  const j = await r.json().catch(() => ({}));
  if (!r.ok || j.merged !== true) throw new CatalogError(`${r.status}${j && typeof j.message === "string" ? `, ${j.message.replace(/\s+/g, " ").slice(0, 100)}` : ""}`, r.status);
  return String(j.sha || "");
}

// board/decision on a commit: pending, success or failure, with one line
// (GitHub shows 140 characters) and the app's item as its link
export async function setStatus(env, sha, state, description, link, guard) {
  if (state === "success" && (!publishOn(env) || !guard)) throw new CatalogError("No approval");
  if (!SHA.test(sha) || !["pending", "success", "failure"].includes(state)) throw new CatalogError("Not a status");
  const tok = await token(env, { statuses: "write", metadata: "read" });
  if (state === "success" && !(await guard())) throw new CatalogError("The decision changed");
  const r = await gh(env, tok, `/statuses/${sha}`, { method: "POST",
    body: JSON.stringify({ state, context: STATUS, description: String(description || "").replace(/\s+/g, " ").trim().slice(0, 140), ...(link ? { target_url: link } : {}) }) });
  if (!r.ok) throw new CatalogError(`GitHub did not take the status (${r.status})`);
}

// One change to a file on main: `change` gets its text and gives the new
// text, or null for nothing to do. GitHub takes the write only when the file
// is still the one that was read (its blob's sha), so a change made
// meanwhile is refused, not lost. Returns the new commit's sha, or null
export async function editFile(env, path, message, change) {
  if (!publishOn(env)) throw new CatalogError("Catalog changes are off");
  const tok = await token(env, { contents: "write", metadata: "read" });
  const had = await readFile(env, path, BRANCH, tok);
  if (!had) throw new CatalogError(`The catalog has no ${path}`);
  const next = change(had.text);
  if (next === null || next === had.text) return null;
  const r = await gh(env, tok, `/contents/${path}`, { method: "PUT", body: JSON.stringify({ message, content: toB64(next), sha: had.sha, branch: BRANCH }) });
  if (r.status === 409) throw new CatalogError(`${path} changed while the Board wrote it. Press it again.`);
  if (!r.ok) throw new CatalogError(`GitHub did not take the change to ${path} (${r.status})`);
  const j = await r.json().catch(() => ({}));
  return (j.commit && String(j.commit.sha || "")) || "";
}
