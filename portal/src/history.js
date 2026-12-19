// An item's history: every text change is kept in edits (who, when, via
// what, the old and new text), and stream() mixes it with the steps, files,
// interest and comments in time order, as each viewer may see it.
import { now } from "./db.js";

// One text change, as a statement to run beside the change itself
export const editRow = (db, { requestId, commentId = null, field, old, neu, personId = null, via = null, kind = "edit" }) =>
  db.prepare("INSERT INTO edits (request_id, comment_id, field, old, new, person_id, via, kind, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)")
    .bind(requestId, commentId, field, String(old ?? ""), String(neu ?? ""), personId, via, kind, now());

// Translations made before edits existed (migrations/0026_edits.sql runs the same)
export const BACKFILL_SQL = [
  `INSERT INTO edits (request_id, field, old, new, via, kind, created_at)
     SELECT id, 'title', orig_title, title, 'Workers AI', 'translate', MAX(created_at, updated_at) FROM requests WHERE orig_title IS NOT NULL`,
  `INSERT INTO edits (request_id, field, old, new, via, kind, created_at)
     SELECT id, 'body', orig_body, COALESCE(body, ''), 'Workers AI', 'translate', MAX(created_at, updated_at) FROM requests WHERE orig_body IS NOT NULL`,
  `INSERT INTO edits (request_id, comment_id, field, old, new, via, kind, created_at)
     SELECT request_id, id, 'comment', orig_body, body, 'Workers AI', 'translate', created_at FROM comments WHERE orig_body IS NOT NULL`,
];
