-- The handheld of a person who has a bug too ("Same here"). NULL: a vote for an
-- idea, or one from before this
ALTER TABLE votes ADD COLUMN handheld TEXT;
