-- "Only mine" in the Control Room's For you (src/for-you.js): 1 when this
-- maintainer's lane leaves out what waits for any maintainer. 0, everything,
-- until they pick it. It counts only while another maintainer has everything.
ALTER TABLE people ADD COLUMN only_mine INTEGER NOT NULL DEFAULT 0;
