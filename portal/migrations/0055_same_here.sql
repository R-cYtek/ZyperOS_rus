-- The handheld of a person who has a bug too ("Same here"). NULL: a vote for an
-- idea, or one from before this. Everything here is added, and the Worker from
-- before this runs with it.
ALTER TABLE votes ADD COLUMN handheld TEXT;
CREATE INDEX votes_on ON votes(request_id) WHERE handheld IS NOT NULL;
-- The handhelds of an item's votes that count, each once, kept on the item, so its
-- page reads no vote. They are made again with its count: each write that can change
-- one sets votes_n (0043), and so does the timer. The rule is vote_counts' own
ALTER TABLE requests ADD COLUMN same_on TEXT;
CREATE TRIGGER same_on_votes AFTER UPDATE OF votes_n ON requests
  WHEN NEW.same_on IS NOT NULL OR EXISTS (SELECT 1 FROM votes WHERE request_id = NEW.id AND handheld IS NOT NULL) BEGIN
  UPDATE requests SET same_on = (SELECT group_concat(DISTINCT v.handheld) FROM votes v JOIN people p ON p.id = v.person_id
    WHERE v.request_id = NEW.id AND v.handheld IS NOT NULL AND p.blocked = 0 AND p.deleted_at IS NULL
      AND (v.imported = 1 OR (p.seasoned_at IS NOT NULL AND p.seasoned_at <= CAST(strftime('%s', 'now') AS INTEGER) * 1000))) WHERE id = NEW.id; END;
-- An item's page shows it, so a new one ends the kept page (as 0043 has it for the others)
CREATE TRIGGER changes_requests_same AFTER UPDATE OF same_on ON requests WHEN OLD.same_on IS NOT NEW.same_on BEGIN UPDATE changes SET n = n + 1 WHERE id = 1; END;
-- When a "Still broken" made this pull request a part of the item only. A maintainer
-- gives the last ones back in one press (giveBack in src/maint.js)
ALTER TABLE prs ADD COLUMN sent_back INTEGER;
