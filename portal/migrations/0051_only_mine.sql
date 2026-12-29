-- "Only mine" in the Control Room's For you (src/for-you.js): 1 when this
-- maintainer's lane leaves out what waits for any maintainer. 0, everything,
-- until they pick it. It counts only while another maintainer has everything.
ALTER TABLE people ADD COLUMN only_mine INTEGER NOT NULL DEFAULT 0;

-- Whether another maintainer has everything is asked with each lane and with
-- each look of an open page (four a minute). By this it reads the maintainers'
-- roles, a few, and not the role of everybody who ever signed in with GitHub.
CREATE INDEX IF NOT EXISTS role_cache_maint ON role_cache(github_id) WHERE role = 'maint';
