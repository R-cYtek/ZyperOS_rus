// When something was last taken from what visitors see: a hidden or closed
// item, a take-down, a block, a hidden comment, an edit, an account. The last
// copies of pages (src/soft.js) that began before it are not shown again. It
// must be readable when the database refuses, so it is in R2: an object for
// each time, removed/<time, counted down>-<random>, so the first one listed is
// the newest, and two at once never write one key.
const PREFIX = "removed/", END = 1e13, KEEP_MS = 2 * 86400000;
const timeOf = key => END - Number(key.slice(PREFIX.length).split("-")[0]);

export async function markRemoved(env) {
  // No page is kept, so none is old
  if (!(Number(env.PAGE_CACHE_SECONDS) > 0)) return;
  await env.MEDIA.put(`${PREFIX}${String(END - Date.now()).padStart(13, "0")}-${crypto.randomUUID()}`, "");
}
// 0 when nothing was. Throws when R2 does not answer: then no copy is shown
export async function lastRemoved(env) {
  const [o] = (await env.MEDIA.list({ prefix: PREFIX, limit: 1 })).objects;
  return o ? timeOf(o.key) : 0;
}
// The timer: a copy lives a day at most, so its marks go after two
export async function dropMarks(env, t = Date.now()) {
  const old = (await env.MEDIA.list({ prefix: PREFIX })).objects.map(o => o.key).filter(k => timeOf(k) < t - KEEP_MS);
  if (old.length) await env.MEDIA.delete(old);
}

// The steps that only add to what visitors see, or change no words of
// anybody's. Every other step marks: a new one does too, until it is put here.
// inbox/sessions runs a tool's drafts, and each marks for itself (src/mcp/act.js)
const ADDS = new RegExp("^/board/(?:hooks/github|new|me/notify|signout|inbox/sessions(?:/\\d+)?|inbox/\\d+/accept|control-room/machines|comment/\\d+/helpful"
  + "|t/[\\w.-]+/(?:answer|send|report/\\d+/\\w+)|\\d+/(?:vote|follow|comment|works|broken|still|join|claim|claim/approve|media|logs|logs/helped|logs/allow|plan|urgent|needs-design|area|crash))$");
export const onlyAdds = path => ADDS.test(path);
