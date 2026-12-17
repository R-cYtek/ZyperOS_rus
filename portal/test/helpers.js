// Test helpers: an empty database before each test, and quick people and requests.
import { env } from "cloudflare:workers";
import { createPerson, createRequest, setStatus } from "../src/db.js";

const TABLES = ["updates", "events", "prs", "claim_people", "claims", "done_items", "media", "comments", "follows", "votes",
  "requests", "login_links", "sessions", "identities", "role_cache", "settings", "webhook_deliveries", "people"];
export async function wipe() {
  await env.DB.batch(TABLES.map(t => env.DB.prepare(`DELETE FROM ${t}`)));
}
export const person = (name = "sami", o = {}) => createPerson(env.DB, { name, ...o });
export async function request(o = {}) {
  const id = await createRequest(env.DB, { kind: "idea", title: "A request", body: "", handheld: "GKD Pixel 2", ...o });
  if (o.status && o.status !== "new") await setStatus(env.DB, id, o.status, "Set by the test");
  return id;
}
export async function vote(requestId, personId) {
  await env.DB.prepare("INSERT INTO votes (request_id, person_id) VALUES (?, ?)").bind(requestId, personId).run();
}
