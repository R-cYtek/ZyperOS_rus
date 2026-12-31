-- ZyperBot checks the test reports that wait for a check (src/reports-bot.js),
-- and each check says who made it and can be taken back (src/runs.js).
--
-- The last answer on a report: whose (a maintainer, a moderator, or ZyperBot's
-- own account), with which tool, and when. After an Undo checked is 0 again and
-- these say who took it back. NULL: nobody did yet, or it was before this file.
ALTER TABLE reports ADD COLUMN checked_by INTEGER REFERENCES people(id);
ALTER TABLE reports ADD COLUMN checked_via TEXT;
ALTER TABLE reports ADD COLUMN checked_at INTEGER;
-- The ones that wait: the timer asks for them at each tick, so it reads these
-- alone and not every report
CREATE INDEX reports_waiting ON reports(sent_at) WHERE sent_at IS NOT NULL AND logs_ok = 0 AND checked = 0;
-- A line for #general that may not go before a time: a new rank that ZyperBot's own
-- count gave, while the Triage station still offers its Undo (src/bones.js)
ALTER TABLE shouts ADD COLUMN not_before INTEGER;
-- What ZyperBot said of a report: one a report, read once. verdict NULL: no
-- answer yet (error says why, after the last try). The row is there before the
-- call goes out, so a call that is cut short is counted, and no second tick asks too
CREATE TABLE report_reviews (
  report_id INTEGER PRIMARY KEY REFERENCES reports(id),
  verdict TEXT CHECK (verdict IN ('real', 'not_real', 'unsure')),
  confidence TEXT,
  why TEXT,
  error TEXT,
  -- how often Claude was asked: each counts toward the day's reviews
  calls INTEGER NOT NULL DEFAULT 1,
  -- a call is on its way since then; NULL when none is
  asked_at INTEGER,
  model TEXT,
  input_tokens INTEGER,
  cache_read_tokens INTEGER,
  cache_write_tokens INTEGER,
  output_tokens INTEGER,
  -- US dollars x 1,000,000, from the model's price per token
  cost_micro INTEGER,
  -- the last call; when it counted the report itself; when somebody took that back
  created_at INTEGER NOT NULL,
  acted_at INTEGER,
  undone_at INTEGER
);
CREATE INDEX report_reviews_at ON report_reviews(created_at);
-- Only the Control Room's line reads these (changes, 0043)
CREATE TRIGGER changes_report_reviews_insert AFTER INSERT ON report_reviews BEGIN UPDATE changes SET n = n + 1 WHERE id = 2; END;
CREATE TRIGGER changes_report_reviews_update AFTER UPDATE ON report_reviews BEGIN UPDATE changes SET n = n + 1 WHERE id = 2; END;
CREATE TRIGGER changes_report_reviews_delete AFTER DELETE ON report_reviews BEGIN UPDATE changes SET n = n + 1 WHERE id = 2; END;
