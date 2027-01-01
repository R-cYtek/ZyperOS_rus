-- "Send it and put it away": a third answer to a reply about a contributor's pull
-- request (src/decisions.js). later is what the asker named, as JSON:
-- { after, plan, items }, the version the pull request waits for, and the items
-- to plan and for which version. held: that answer keeps the pull request out
-- of the person's lists (src/pull-holds.js), and seen is the time of the read of
-- GitHub that their page showed. It counts only while the answer does, so a
-- take-back changes the decision alone. Everything is added, and the Worker from
-- before this runs with it.
ALTER TABLE decisions ADD COLUMN later TEXT;
ALTER TABLE decisions ADD COLUMN held INTEGER NOT NULL DEFAULT 0;
ALTER TABLE decisions ADD COLUMN seen INTEGER;
CREATE INDEX decisions_held ON decisions(person_id) WHERE held = 1;
