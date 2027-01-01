// Which card the page takes for the one chosen (ui/app.js): never the stock
// card, which it never chooses itself and which is written only once the
// player says so; never another card put in the chosen one's place; and a
// card that was out, or had another in its place, is chosen again by hand,
// with the review's box unticked. The page's own functions, on made-up cards.
import assert from "node:assert";
import { readFileSync } from "node:fs";

const page = readFileSync(new URL("../ui/app.js", import.meta.url), "utf8");
const words = readFileSync(new URL("../ui/i18n.js", import.meta.url), "utf8");
const names = ["selected", "inPlace", "another", "isStock", "stockAgreed", "eraseKey", "choosable", "left", "looked",
	"cardChanged", "endReview", "refresh", "readStock", "answerStock", "problem", "stockText", "holdCard", "wroteCard", "zyper", "stockNames",
	"stockBoards", "boardNeeded", "boardKept", "boardFor", "boardParts", "boardChipText", "panelName", "setBoard", "installTarget",
	"defaultAction", "refreshAction", "chooseWant", "pickedBoard", "pickSaid", "planFor", "boardValue", "gamesFirst"];
const source = names.map((n) => {
	const m = page.match(new RegExp(`^(?:async )?function ${n}\\(.*?^}`, "ms"));
	assert(m, `ui/app.js has no function ${n}`);
	return m[0];
}).join("\n");
const constants = ["FLOW", "LARGE"].map((n) => {
	const m = page.match(new RegExp(`^const ${n} = .*;$`, "m"));
	assert(m, `ui/app.js has no const ${n}`);
	return m[0];
}).join("\n");
// What the functions call that isn't theirs: the rest of the page. Rust
// answers the cards listed now, and the stock card read
const rest = `
	const cardDevice = (c) => (c && c.device) || null;
	const updatable = () => false;
	const offered = () => [];
	const window = { zMig: { migrate() {} } }, motorOn = () => false;
	const BOARDS = { r36s: true }, PANELS = {}, DEVICE = { r36s: "R36S" }, DEFAULT_PANEL = "4";
	let boardTab = null;
	const boardTabOf = () => "Original Hardware";
	const onlyAdds = (c) => state.action === "games" && !!c.key;
	const cardLeftOut = () => false, applies = () => false, easyOver = () => false, prefetchSync = () => {}, sfx = () => {};
	const zEnd = { cards() {} };
	const update = { state: null }, sentence = (t) => t;
	let listed = [], stockRead = null;
	const invoke = async (command) => (command === "list_cards" ? listed : stockRead);
	const render = () => {}, show = (s) => { state.screen = s; };`;
const { state, ...f } = new Function(`${words}; const state = {}; ${constants}; ${rest}; ${source};
	return { state, ${names}, list: (c) => { listed = c; }, answer: (s) => { stockRead = s; } };`)();

const card = (key, more = {}) => ({ id: "disk4", key, size_bytes: 64, ...more });
const mine = card("mine"), stock = card("stock");

// The board list removes each row's common name from its buttons.
// Keep the RX6H selectable by name and the donor panel in a single label.
{
	const rx6h = f.boardParts({ id: "rx6h", name: "RX6H", clone: "rx6h" });
	assert.strictEqual(f.boardChipText(rx6h, rx6h.name, false), "RX6H");
	const pro = f.boardParts({ id: "r36prop4", name: "XiFan R36 Pro (K36 · Panel 4 screen)", clone: "r36prop4" });
	assert.deepStrictEqual(pro, { name: "XiFan R36 Pro", panel: "K36 · Panel 4" });
	assert.strictEqual(f.boardChipText(pro, pro.name, false), "K36 · Panel 4");
	const k36 = f.boardParts({ id: "k36p4", name: "K36 · Panel 4", clone: "k36p4" });
	assert.strictEqual(f.boardChipText(k36, k36.name, false), "Panel 4");
}

// A window just opened, on the Card step
function start(more = {}) {
	Object.assign(state, { cards: [], cardId: null, cardKey: "", cardSize: undefined, cardLeft: false, stocks: [],
		stockOk: null, eraseFor: null, step: "card", reached: 1, drive: {}, deviceByHand: false, device: null,
		want: null, action: null, setup: "later", screen: "main", finishedOk: false, finishedWrote: false, looking: false, stockReading: false,
		board: null, boardFromRead: false, stock: null, cardWrite: null, dark: false, session: {}, games: { paths: [] }, boards: {} }, more);
}
// The page's look at the readers (refresh), with these cards listed now
const look = async (...cards) => { f.list(cards); await f.refresh(); };
// A card clicked on the Card step: a row the page lets be clicked
function click(c) {
	assert(f.choosable(c), `the row of ${c.key} can be clicked`);
	state.cardId = c.id;
	f.cardChanged();
}
// "Read my stock card", answered with the stock card where it is now
const readStock = async (c) => {
	f.answer({ found: "read", boards: [], file: "rk3326-r36s-linux.dtb", card: c.id, key: c.key });
	await f.readStock("read_stock_card");
};
// Past the Card step, as far as the Board step, where the stock card is read
const toBoard = () => Object.assign(state, { step: "board", reached: 3 });

// The card chosen, there all along
start(); await look(mine);
assert.strictEqual(f.selected(), mine, "the only card, chosen up to the Card step");
await look(); await look(card("mine"));
assert.strictEqual(f.selected(), state.cards[0], "up to the Card step the card back is chosen again by the page");

// Up to the Card step the only card is chosen, never one of two, a large
// disk with nothing on it, or the stock card
start(); await look(mine, card("other", { id: "disk5" }));
assert.strictEqual(state.cardId, null, "two cards: none until one is clicked");
start(); await look(card("big", { size_bytes: 512e9 }));
assert.strictEqual(state.cardId, null, "a large disk with no ZyperOS may be no card");
start(); await readStock(stock); await look(stock);
assert.strictEqual(state.cardId, null, "the stock card is never chosen by the page");

// Two readers: the card chosen, the stock card read in the other, the card
// chosen taken out, and back to the Card step. The stock card is the only
// card, and it isn't chosen
start(); await look(mine); toBoard();
const stock5 = card("stock", { id: "disk5" });
await look(mine, stock5); await readStock(stock5);
await look(stock5);
Object.assign(state, { step: "card" }); await look(stock5);
assert.strictEqual(f.selected(), null, "two readers: the stock card isn't chosen with no click");
assert.notStrictEqual(state.cardId, "disk5");

// One reader: the stock card where the card chosen was. Its row can't be
// clicked, and chosen as a click would, it is still not the card
start(); await look(mine); toBoard();
await look(); await look(stock); await readStock(stock);
assert.strictEqual(f.selected(), null, "the stock card in the chosen card's reader");
Object.assign(state, { step: "card" }); await look(stock);
assert(!f.choosable(stock), "the stock card's row can't be clicked");
state.cardId = stock.id; f.cardChanged();
assert.strictEqual(f.selected(), null, "the stock card, chosen with no answer to its question");
// Known by its ids once it was out, in any reader
await look(); await look(card("stock", { id: "disk6" }));
assert(f.isStock(state.cards[0]), "the stock card, back in another reader");
assert.strictEqual(state.cardId, null);
// A ZyperOS card read for its board is no card to keep: it may be the one to
// write. Nor is one whose boot file couldn't be read
for (const found of ["zyperos", "unread"]) {
	const ours = card("ours", { device: "r36s" });
	start(); await look(ours); toBoard();
	f.answer({ found, named: false, boards: [], file: "", card: ours.id, key: ours.key });
	await f.readStock("read_stock_card");
	assert.strictEqual(state.stock.error, undefined, "read with no fault of the page's own");
	assert(!f.isStock(ours) && f.selected() === ours, "a ZyperOS card read for its board stays the card chosen: " + found);
}
start(); await look(); await look(stock); toBoard(); await readStock(stock);
await look(); await look(card("stock", { id: "disk6" }));
// Its own question answered: then it is the card chosen
state.stockOk = "stock";
click(state.cards[0]);
assert.strictEqual(f.selected(), state.cards[0], "the stock card, once the player said so");

// A card that was out is chosen again by hand, even with the same ids, and
// the review's box is unticked
start(); await look(mine); toBoard();
state.eraseFor = f.eraseKey(mine);
await look();
assert.strictEqual(state.eraseFor, null, "the box is unticked as the card goes");
await look(card("mine"));
assert.strictEqual(f.selected(), null, "a card with the same ids and size, after the chosen one was out");
click(state.cards[0]);
assert.strictEqual(f.selected(), state.cards[0], "chosen again by hand");
assert.strictEqual(state.eraseFor, null);
// Another card seen between, and the chosen one back before a look saw it out
start(); await look(mine); toBoard();
await look(card("other")); await look(card("mine"));
assert.strictEqual(f.selected(), null, "another card was seen in its place");
// A copy of the stock card chosen, the stock card read in the same reader,
// out for one look, and in again
start(); await look(stock); toBoard();
await readStock(stock);
assert.strictEqual(f.selected(), null, "the card chosen has the stock card's ids");
await look(); await look(card("stock"));
assert.strictEqual(f.selected(), null, "the stock card, out for one look and back");

// The same ids on a card of another size (Windows keys have no disk size)
start(); await look(mine); toBoard();
await look(card("mine", { size_bytes: 128 }));
assert.strictEqual(f.selected(), null, "the same ids, another size");

// Ids that couldn't be read: never the card, even where a blank one was
start(); await look(card("")); toBoard();
const unread = card("", { unread: true });
await look(unread);
assert.strictEqual(f.selected(), null, "a card whose ids couldn't be read");
assert(!f.choosable(unread));
await look(card(""));
assert.strictEqual(f.selected(), null, "read again, it may be another card: chosen again");
// Even chosen as the stock card's question would choose it
start(); state.cards = [unread]; state.cardId = unread.id; f.cardChanged();
assert.strictEqual(f.selected(), null, "a card whose ids couldn't be read, just chosen");

// Past the Card step, the card chosen stays chosen while it is out, and
// nothing else is chosen in its place
start(); await look(mine); toBoard();
await look();
assert.strictEqual(state.cardId, "disk4");
await look(card("other", { id: "disk5" }));
assert.strictEqual(state.cardId, "disk4", "nothing else is chosen past the Card step");

// Back from the finished screen. After a write that began, the card is
// chosen again on the Card step
start(); await look(mine); Object.assign(state, { step: "review", reached: 7, finishedWrote: true, screen: "finished" });
f.endReview();
assert.strictEqual(state.step, "card");
assert.strictEqual(state.cardId, null, "after a write that began, the card is chosen again");
// One that didn't begin: the review again, with the card that has ids
start(); await look(mine); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
f.endReview();
assert.strictEqual(state.step, "review");
assert.strictEqual(f.selected(), mine, "a write that didn't begin: the card with ids stays chosen");
// But a blank card is chosen again: the page didn't look while it ran
start(); await look(card("")); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
f.endReview();
assert.strictEqual(f.selected(), null, "a blank card, after a write that didn't begin");
// The finished screen looks at the readers: a card out there counts
start(); await look(mine); Object.assign(state, { step: "review", reached: 7, screen: "finished" });
await look();
assert(state.cardLeft, "a card taken out on the finished screen");

// Past the Card step the card chosen stays chosen, look after look
start(); await look(mine); toBoard(); await look(mine); await look(mine);
assert.strictEqual(f.selected(), mine, "the card chosen, there all along past the Card step");

// The stock card's question goes with the card it chose: another card
// clicked unticks it, and the stock card left alone isn't chosen
const s5 = card("stock", { id: "disk5" });
start(); await look(mine, s5); await readStock(s5);
f.answerStock(true);
assert.strictEqual(f.selected(), state.cards[1], "ticked: the stock card is the card chosen");
click(state.cards[0]);
assert.strictEqual(state.stockOk, null, "another card clicked: the stock card's box is unticked");
await look(s5);
assert.strictEqual(f.selected(), null, "the stock card left alone isn't chosen by the page");
// Ticked, then out: unticked, and back it needs its question again
start(); await look(mine, s5); await readStock(s5); f.answerStock(true);
await look(mine);
assert.strictEqual(state.stockOk, null, "the stock card out: its box is unticked");
await look(mine, s5);
assert(!f.choosable(state.cards[1]), "the stock card back: its question again");
// Past the Card step as well, where nothing is chosen in its place
start(); await look(mine, s5); await readStock(s5); f.answerStock(true); toBoard();
await look(mine);
assert.strictEqual(state.stockOk, null, "past the Card step, the stock card out: its box is unticked");
// Unticked: it isn't the card
start(); await look(mine, s5); await readStock(s5); f.answerStock(true); f.answerStock(false);
assert.strictEqual(f.selected(), null, "unticked: the stock card isn't the card chosen");
// Ticked or not, the page never chooses a stock card, even the only card
start(); await readStock(s5); state.stockOk = "stock"; await look(s5);
assert.strictEqual(state.cardId, null, "a ticked stock card, the only card, isn't chosen by the page");
// Done after the write: the question is asked again
start(); await look(mine, s5); await readStock(s5); f.answerStock(true);
Object.assign(state, { step: "review", reached: 7, screen: "finished", finishedOk: true });
f.endReview();
assert.strictEqual(state.stockOk, null, "Done: the stock card's box is unticked");
// The tick is for the stock card it named, not another one read
const s6 = card("stock2", { id: "disk6" });
start(); await look(s5, s6); await readStock(s5); await readStock(s6); f.answerStock(true);
assert(!f.choosable(state.cards[1]), "another stock card stays refused");
// A stock card read with no ids is known by its reader while it is in,
// and forgotten once that reader is seen empty
const k5 = card("", { id: "disk5" });
start(); await look(mine, k5); await readStock(k5);
assert(f.isStock(state.cards[1]), "a stock card with no ids, by its reader");
await look(mine); await look(mine, card("", { id: "disk5" }));
assert(!f.isStock(state.cards[1]), "its reader seen empty: the card there now isn't the stock card");
// Next on the Board step waits while the stock card is read: the card
// chosen may be the stock card
start(); toBoard(); state.stockReading = true;
assert(f.problem("board"), "Next waits for the stock card's read");
state.stockReading = false;
assert.strictEqual(f.problem("board"), null);
// and so does Erase, also for a handheld with no Board step, picked while
// the card was read
start({ step: "review", action: "fresh" }); state.cardId = mine.id; state.cards = [mine];
state.eraseFor = f.eraseKey(mine); state.stockReading = true;
assert(f.problem("review", mine), "Erase waits for the stock card's read on every handheld");
state.stockReading = false;
assert.strictEqual(f.problem("review", mine), null);
// A stock card whose ids couldn't be read yet (Windows, right after it went
// in): known by its reader while it is in, never chosen, and read again
start(); await look(mine, k5);
f.answer({ found: "unread", boards: [], file: "", card: k5.id, key: null });
await f.readStock("read_stock_card");
assert(f.isStock(state.cards[1]), "a stock card read before its ids is known by its reader");
assert.match(f.stockText(state.stock, []), /Read Again/);
await look(card("a1b2/c3", { id: "disk5" }));
assert(f.isStock(state.cards[0]) && !f.selected(), "its ids read now, still the stock card, and not chosen");
// Known by its reader only: a blank card in another reader isn't the stock card
start(); await look(mine, k5); await readStock(k5);
assert(!f.isStock(card("", { id: "disk6" })), "a blank card in another reader");

// Our own write gives the card new ids: it stays the card chosen, by those, once the write is over
start(); await look(mine); toBoard(); state.cardWrite = "on";
await look(card("half", { unread: true }));
assert(f.selected() && !state.cardLeft, "the card being written stays the card chosen");
f.wroteCard({ ok: true });
await look(card("new"));
assert.strictEqual(f.selected(), state.cards[0], "written: known by its new ids");
assert.strictEqual(state.cardKey, "new");
await look(card("other"));
assert.strictEqual(f.selected(), null, "another card in its place after the write");
// One that failed is chosen again
start(); await look(mine); toBoard(); state.cardWrite = "on"; f.wroteCard({ ok: false });
await look(card("mine"));
assert.strictEqual(f.selected(), null, "a write that failed: the card is chosen again");
// Adding files erases nothing: the same card put back is the card chosen, and no other is
start(); await look(mine); toBoard(); state.action = "games";
await look(); await look(card("mine"));
assert.strictEqual(f.selected(), state.cards[0], "adding files: the same card, back");
await look(card("other"));
assert.strictEqual(f.selected(), null, "adding files: another card");
await look(); await look(card(""));
assert.strictEqual(f.selected(), null, "adding files: a card with no ids");

assert.notStrictEqual(f.eraseKey(card("mine")), f.eraseKey(card("other")), "the box ticked is for one card");

// Read Again can see a different card in the same reader. A panel alone
// must not inherit the board that the first card selected automatically.
const models = ["v21", "v22", "v30"].map((id) => ({ id, name: "R36S-" + id.toUpperCase(), panel: "4v22" }));
const pickBoard = (action, target) => {
	start({ device: "r36s", want: action, action, boards: { r36s: [{ id: "not-sure" }, ...models] }, cards: [target] });
	f.holdCard(target);
	toBoard();
};
const readOurs = async (key, boards, named, id = "disk5") => {
	f.answer({ found: "zyperos", key, card: id, boards, named });
	await f.readStock("read_stock_card");
	assert.strictEqual(state.stock.error, undefined);
};
const panel = models.map((b) => b.id);
pickBoard("fresh", mine);
await readOurs("named", ["v21"], true);
assert.strictEqual(state.board, "v21");
assert.strictEqual(f.problem("board"), null);
f.answer(null);
await f.readStock("pick_stock_tree");
assert.strictEqual(state.board, "v21", "closing the file chooser keeps the previous read");
await readOurs("panel", panel, false);
assert.strictEqual(state.board, null, "a panel-only card cannot inherit V21 from the last read");
assert.strictEqual(f.boardFor("r36s", "fresh"), null);
assert(f.problem("board"), "Next waits for a choice even when the old board fits");
await readOurs("single", ["v21"], false);
assert(f.problem("board"), "a panel alone does not select even its only matching row");
await readOurs("named", ["v21"], true);
f.setBoard("v21");
await readOurs("panel", panel, false);
assert.strictEqual(state.board, "v21", "a manual choice of the same board still counts");
assert.strictEqual(f.problem("board"), null);
await readOurs("other-panel", ["v22", "v30"], false);
assert(f.problem("board"), "an incompatible manual choice is cleared");
await readOurs("named", ["v21"], true);
await readOurs("blank", [], false);
assert.strictEqual(state.board, null, "a card without board information clears the previous automatic choice");
f.answer({ found: "read", card: "disk5", key: "stock", boards: ["v21"] });
await f.readStock("read_stock_card");
assert.strictEqual(state.board, "v21", "a single stock tree can still select its board");
assert(f.isStock(card("stock", { id: "disk5" })), "reading a stock tree still protects the stock card");
await readOurs("panel", panel, false);
assert(f.problem("board"), "the previous stock tree cannot decide a panel-only read");

const installed = card("target", { device: "r36s", board: "v22" });
pickBoard("fresh", installed);
await readOurs("target", ["v22"], true, installed.id);
assert.match(f.stockText(state.stock, [models[1]]), /card you are installing on/i);
assert.strictEqual(state.board, null, "the target's old board is not proof of the new handheld's board");
assert(f.problem("board"), "a named target still needs a choice");
assert.strictEqual(f.selected(), installed, "the target is still the card selected for the install");
await readOurs("target", panel, false, installed.id);
assert.match(f.stockText(state.stock, models), /card you are installing on/i);
assert(f.problem("board"));
await readOurs("another-key", ["v30"], true, installed.id);
assert.strictEqual(state.board, "v30", "a different card in the same reader can identify the board");
pickBoard("update", installed);
await readOurs("named", ["v21"], true);
await readOurs("panel", panel, false);
assert(f.boardKept("r36s", "update"), "an ambiguous read leaves Update on the target's own settings");
assert.strictEqual(f.boardFor("r36s", "update").id, "v22");

// The source can become the destination without another read. Exercise
// both ways to do that, through the same actions as the page.
const boardResult = () => {
	const plan = f.planFor(f.selected());
	return { needsChoice: !!f.problem("board"), write: f.boardValue(plan.board, plan.motor) };
};
const afterChange = async (change, manual) => {
	const source = card("source", { id: "disk5", device: "r36s", board: "v22" });
	pickBoard(change === "action" ? "update" : "fresh", change === "action" ? source : mine);
	if (change === "destination") await look(mine, source);
	await readOurs(source.key, ["v22"], true, source.id);
	assert.strictEqual(state.boardFromRead, true);
	assert.strictEqual(boardResult().write, "v22", "a named source selects its board before the change");
	if (manual) f.setBoard("v22");
	if (change === "action") f.chooseWant("fresh");
	else click(source);
	assert.strictEqual(f.selected(), source);
	assert(f.installTarget(state.stock));
	return { ...boardResult(), fromRead: state.boardFromRead, board: state.board };
};
const blocked = { needsChoice: true, write: null, fromRead: false, board: null };
const chosen = { needsChoice: false, write: "v22", fromRead: false, board: "v22" };
assert.deepStrictEqual({
	action: await afterChange("action", false),
	destination: await afterChange("destination", false),
	manualAction: await afterChange("action", true),
	manualDestination: await afterChange("destination", true),
}, { action: blocked, destination: blocked, manualAction: chosen, manualDestination: chosen });

// An unrelated destination does not invalidate a good read. Moving the
// source to another reader does not make it a different card.
pickBoard("update", mine);
await readOurs("source", ["v22"], true);
f.chooseWant("fresh");
assert.deepStrictEqual(boardResult(), { needsChoice: false, write: "v22" });
const movedSource = card("source", { id: "disk6", device: "r36s", board: "v22" });
await look(mine, movedSource);
click(movedSource);
assert.deepStrictEqual(boardResult(), { needsChoice: true, write: null });

// Migration can select New Install directly, outside the action page.
pickBoard("update", installed);
await readOurs(installed.key, ["v22"], true, installed.id);
assert.strictEqual(f.boardFor("r36s", "fresh"), null, "a New Install preview must use its own action");
state.action = "fresh";
assert.deepStrictEqual(boardResult(), { needsChoice: true, write: null }, "the plan checks the current destination too");
assert.strictEqual(f.pickSaid(installed, "board"), "", "the step cannot claim a board was selected");
f.setBoard("v22");
assert.deepStrictEqual(boardResult(), { needsChoice: false, write: "v22" });
assert.match(f.pickSaid(installed, "board"), /V22/);
console.log("check-card: the page writes only the card chosen");
