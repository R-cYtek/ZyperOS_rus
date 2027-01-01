// When an item takes a vote, in one place: the pages, the steps and the list ask here.
// A vote says what comes next, so an idea takes one while nobody has chosen it: no
// version has it and nobody works on it. A bug is not voted on: a person who has it
// too says so, with their handheld, until there is a version to test. Both are rows of
// the table votes, and none is ever taken away when an item moves on.
export const canVote = r => r.kind === "idea" && ["new", "accepted"].includes(r.status) && !r.planned_for;
export const canSame = r => r.kind === "bug" && ["new", "accepted", "progress"].includes(r.status);
// The same, as SQL about requests r
export const TAKES = "((r.kind = 'idea' AND r.status IN ('new', 'accepted') AND r.planned_for IS NULL) OR (r.kind = 'bug' AND r.status IN ('new', 'accepted', 'progress')))";
// Chosen: a version has it, or somebody works on it
export const chosen = r => r.status === "progress" || (r.status === "accepted" && !!r.planned_for);
