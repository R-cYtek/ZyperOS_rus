-- ZyperBot takes its own steps (src/zyperbot.js): accept, merge and close run
-- at once, with no maintainer's OK, and To review lists them with an Undo.
-- acted_at: when its step ran; undone_at: when a maintainer undid it; moved:
-- the people whose votes a merge moved (ids, comma between), so an Undo gives
-- the post its votes back.
ALTER TABLE bot_reviews ADD COLUMN acted_at INTEGER;
ALTER TABLE bot_reviews ADD COLUMN undone_at INTEGER;
ALTER TABLE bot_reviews ADD COLUMN moved TEXT;
CREATE INDEX bot_reviews_acted ON bot_reviews (acted_at);
