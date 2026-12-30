/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHARE_H
#define ZYPEROS_SHARE_H

/* Share Games: games, with their covers and videos, copied from one ZyperOS
 * handheld to another (DESIGN.md 11.101), and plain files and folders the
 * same way (Files' Send to a Handheld). This is the engine of both ends; the
 * screens are src/share_screen.c's.
 *
 *   finding     the launchers' own datagram on SHARE_PORT, beside Sync's and
 *               the Link Cable's: the sender asks who is there (WHO) and each
 *               handheld that listens answers with its name (HERE). One
 *               listens while its home shows on a network (my pick: Asks on
 *               its home), never in a game; on its own network while
 *               Receive is open (my pick: Receive makes it).
 *   the offer   the sender names an offer (OFFER), the other one opens File
 *               Transfer's server for it alone (src/hare.h's share mode) and
 *               says where (OPEN), and the sender posts its list there: each
 *               game, its files by File Transfer's roots, sizes and times,
 *               and the BIOS files its system reads. The other one checks
 *               each against its card: a game whose files are there at
 *               those sizes is summed on both ends (CRC-32, zlib's), the
 *               same sums are "Already here", others "Another copy here"
 *               and stay as they are (my pick: Keep the one there); the
 *               rest is new, in the order sent while the card's room holds
 *               (HARE_RESERVE kept free), the rest "No room". Then its
 *               player says Take Them or Not Now.
 *   the files   taken, the sender signs in with a token made for this share
 *               and sends each file the other one took as the File Transfer
 *               page sends an upload, to the path the other one chose: what
 *               it keeps first (GET /api/upload), then the rest (PUT
 *               /api/file from that byte). A connection that breaks keeps
 *               the part there; the sender asks again every two seconds and
 *               goes on from the byte kept, for as long as the page would
 *               (HARE_PAUSE_MS) with no more of it in. A file its own card
 *               gives no more of, or that the other one refuses, ends the
 *               send there, the rest of its rows left. Nothing it did not
 *               take is accepted there, at any path or size.
 *
 * PLAIN FILES AND FOLDERS (share_send_paths) go by the same steps, an offer
 * of items in place of games. Where an item lands is its place on the
 * sender's card:
 *
 *   in one of File Transfer's roots (src/xfer.h: roms, music, books,
 *   videos, bgm, saves; card2 when both have a second card in): the same
 *   root, the same path under it. Never states, and bios only where the
 *   other handheld's launcher says so (place_ok below).
 *
 *   anywhere else on the card (a folder of the player's own at its top, an
 *   app's folder): a folder at the other card's top, Received, under the
 *   item's own name: Received/<folder>/..., Received/<file>. The same for
 *   an item of the second card when the other one has none in. Received is
 *   a place only a share's server writes (xfer.h's xfer_set_share).
 *
 *   never, at either end: ZyperOS and its names with a dot or a dash and more
 *   (ZyperOS.prev, zyperos-logs.tar.gz), TortOS, Apps, .userdata, Emulators,
 *   Developer and Save States at the top of either card, the states' folder, any file or folder whose name
 *   starts with a dot, a name a card cannot keep (xfer_name_ok), a link,
 *   and anything xfer_resolve refuses. The sender refuses such a path
 *   before anything is sent; a list that names one is refused whole.
 *
 * WHERE A PEER'S FILES LAND IS THE RECEIVER'S TO SAY, never the list's. Each
 * file of an offer, a game's and a BIOS row's too, is asked of the launcher
 * (share_recv_cfg's place_ok) by the page path it would be written to, when
 * the offer is judged and again at Take Them. A row with one file that has
 * no place - refused there, no folder here for its system, or refused by
 * File Transfer's rules - is "not taken here" whole (SG_REFUSED): nothing of
 * it is summed, given room, taken or accepted, and the sender's row says
 * the same and ends left, its send done with the rest.
 *
 * A game is judged whole: one with every file here is summed; one with some of
 * its files here at their sizes and the rest not here at all (a send that
 * stopped, a power cut) is summed for the ones here, and with the same bytes
 * the rest goes, new, its bytes the ones that go. A file here in another size
 * or with other bytes makes it another copy, and nothing of it goes. A cover
 * or a video here in any bytes stays and says nothing of the game: a
 * handheld makes a cover smaller as it comes.
 *
 * An item is judged a file at a time, not whole as a game is: a file that
 * is not there is new and goes; one there at the same size is summed on
 * both ends, and the same sums are "Already here"; one there with other
 * bytes stays exactly as it is and is never replaced. Its row says new when
 * any of its files goes, Already here when all are the same, Another copy
 * here otherwise, and its bytes are the bytes that go. The room is the
 * games' rule: items in the order sent while the card's room holds, and one
 * that does not fit is "No room" whole, with nothing of it made there.
 *
 * THE LIST the sender posts (POST /share/offer) is lines of tab-separated
 * fields, the first "ZSHARE1<TAB>the sender's name". A name in it is plain
 * bytes, never an escape: nothing decodes one. The bytes the receiver's
 * checks and place_ok see are the bytes share_allowed takes and the bytes
 * written (the engine spells a path as a link only where File Transfer's
 * one decoder reads it back), so a file named "a%20b" lands as "a%20b",
 * and one sent as "%2ehidden" is that name on the card, never ".hidden".
 * Then:
 *
 *   game  TITLE FOLDER TAG FILE   a game: its Roms folder, its system's
 *                                 tag, its launch path under the folder
 *   file  roms REL SIZE MOD       a file of the game above, under Roms
 *   bios  REL SIZE MOD FOLDER     a BIOS file under Bios, for that system
 *   item  ROOT PATH KIND          a plain item: ROOT a root's name, or
 *                                 "card" for anywhere else on the card;
 *                                 PATH its path under that (empty for a
 *                                 root's own folder sent whole); KIND
 *                                 "file" or "folder"
 *   file  ROOT REL SIZE MOD       a file of the item above: REL under
 *                                 ROOT, PATH itself or below it
 *
 * A receiver that does not know a line refuses the list whole (400) and its
 * offer is over at once (409 is a list it was not waiting for), so one
 * from before items refuses an offer of them and nothing is sent. Its answer
 * to a list it took (GET /share/answer) is "ask" or "checking" with a
 * "want<TAB>index" for each file whose sum it needs, then "take" (or "over")
 * with "token<TAB>...", a "row<TAB>index<TAB>kind<TAB>bytes<TAB>place" for
 * each row as it judged it and a "put<TAB>index<TAB>page path" for each
 * file that goes; "no" for Not Now. "over" is the share ended from the
 * receiving end (its Cancel Now, its Stop After This): a file's request that
 * is refused for it says so (hare.h's HARE_SHARE_OVER), the sender asks for
 * the answer when one breaks or is refused with no word of it, and ends
 * stopped.
 * From "take" on the sender says the token with every request
 * (X-Share-Token), which is what proves it at an address other than the one
 * the offer came from (share_recv_peer). A file's folders are made there
 * when the sender first asks for that file, so a row that never starts
 * leaves none.
 *
 * WHO is asked on every network the handheld is on, by each one's own
 * broadcast address (share_broadcasts). After Not Now the same address is
 * answered BUSY for SHARE_GONE_MS.
 *
 * The receiving end runs on the launcher's own thread (share_tick, and
 * hare_poll for its server), its sums on a thread of their own; the sending
 * end on a thread of its own, its screens reading a snapshot (share_send_now),
 * and its sums on another: it goes on asking for the answer while they are
 * made, so the other one's offer stays however big the games are.
 * No SDL: tools/share-serve.c and tools/share-send.c run each end over a
 * scratch card for tools/share-check.py. */

#include <stdbool.h>
#include <stddef.h>

#include "sendplan.h"

#define SHARE_PORT        56397   /* beside Sync's 56398 and the Link Cable's 56399 */
#define SHARE_NAME_MAX    24      /* LINK_NAME_MAX */
#define SHARE_NEAR        6
#define SHARE_GAMES       48      /* games in one offer, or plain items */
#define SHARE_FILES       4096    /* files in one offer, BIOS files with them: a port can have some thousand */
#define SHARE_TITLE_MAX   96
#define SHARE_PLACE_MAX   160     /* where a row lands, for the screens */
#define SHARE_SEEN_MS     3000u   /* a handheld not heard this long is gone */
#define SHARE_GONE_MS     30000u  /* an offer whose sender stopped asking this long is over;
                                   * an end nobody closed this long closes itself */
#define SHARE_HELD_MS     6000u   /* no byte this long while files move: the other one is out of reach (LINK_LOST_MS) */
#define SHARE_ASK_EVERY_MS 2000u  /* a sender that lost the other one asks this often (the page's RESUME.ask) */

/* ---- who is near --------------------------------------------------------- */

typedef struct {
	char name[SHARE_NAME_MAX];
	char addr[16];
	unsigned seen;
} share_near;

/* ---- a game in an offer, as each end sees it ------------------------------- */

typedef enum {
	SG_NEW,        /* not on the other card, or a part of it is: what is not there goes */
	SG_CHECKING,   /* there at the same sizes, all of it or a part: its sums are being compared */
	SG_SAME,       /* there, the same bytes: Already here */
	SG_OTHER,      /* there in another copy: it stays as it is */
	SG_NO_ROOM,    /* new, past the room the other card has */
	SG_BIOS,       /* a BIOS file the other card lacks, for a game that goes */
	SG_REFUSED,    /* not taken here: a file of it has no place this handheld
	                * lets a share write to (share_recv_cfg's place_ok, and
	                * File Transfer's own rules), no folder here for its
	                * system, or a path too long to ask the server for.
	                * Nothing of it goes. */
} share_game_kind;

typedef enum {
	SF_WAIT, SF_MOVING, SF_IN, SF_SKIPPED, SF_LEFT
} share_file_state;

typedef struct {
	char title[SHARE_TITLE_MAX];   /* the shelf's name, or the BIOS file's */
	char folder[64];               /* its Roms folder (a BIOS file: the system's it is for) */
	share_game_kind kind;
	unsigned long long bytes;      /* its files' sizes; of a game a part of which is there, the
	                                * ones that go */
	unsigned long long done;       /* of them, on the other card */
	share_file_state state;
	/* Where it lands there: the File Transfer page path of the folder it
	 * goes into ("roms/Game Boy Advance", "music/Albums", "received"; a
	 * root's own folder sent whole: the root, "music"). A plain item's
	 * `title` is its name, its `folder` is empty, and its `bytes` are the
	 * bytes that go: on the sender all of them until the other one has
	 * judged it. A name too long for it is cut at a whole character. */
	char place[SHARE_PLACE_MAX];
} share_row;

/* ---- the receiving end --------------------------------------------------- */

typedef enum {
	SR_OFF,        /* not listening */
	SR_LISTENING,  /* answering WHO, waiting for an offer */
	SR_OPENING,    /* an offer named: its list on its way */
	SR_ASKING,     /* its list in: the player's yes or no */
	SR_MOVING,     /* taken: files coming */
	SR_HELD,       /* taken, no byte for SHARE_HELD_MS: the other one out of reach */
	SR_DONE,       /* every file it took in (or the sender stopped) */
	SR_REFUSED,    /* Not Now: said to the sender */
} share_recv_stage;

/* Where this card's folders are, and its server's files: the launcher's
 * P_ROMS, P_CARD, the shared folder and res/web, as hare_start takes them.
 * The sending end reads the first three too, for the place of each path it
 * is given: share_recv_init comes before share_send_paths. `dest` names
 * where a system's games go on the card the player picked (0 the System
 * Card, 1 the Second Card): the File Transfer page path of that system's
 * folder there ("roms/Game Boy Advance", "card2/roms/gba"); NULL is the
 * System Card's "roms/<folder>" alone. `free` the room on that card, in
 * bytes; NULL asks statvfs of P_ROMS. A plain item's room is its own
 * place's card's: the Second Card's for one that lands there. */
typedef struct {
	const char *roms, *card, *shared, *web;
	bool (*dest)(const char *folder, int card, char *out, size_t n);
	bool (*free)(int card, unsigned long long *bytes);
	/* A game whose every file is in, by its folder and launch path there
	 * (the page path's tail): for its shelf */
	void (*landed)(const char *folder, const char *page_dir, const char *file);
	/* A plain item whose every file that goes is in: the root it is in
	 * ("roms", "music", ..., "received"), the page path of the folder it
	 * went into (its row's `place`, whole however long) and its name there
	 * ("" for a root's own folder sent whole), so a shelf or the music
	 * list is read again. NULL: nobody is told. */
	void (*item_landed)(const char *root, const char *page_dir, const char *name);
	/* WHERE A SHARE MAY WRITE is this handheld's to say, never the
	 * sender's: asked for every file of an offer, with the page path it
	 * would be written to ("roms/Game Boy Advance/x.gba",
	 * "bios/scph5501.bin", "received/Trip/a.png"; the names as they would
	 * be on the card, byte for byte, never an escape) and, of a game's row,
	 * the file the game starts by, under its system's folder ("x.gba"): NULL
	 * for a plain item's or a BIOS row's. So a port's row can be held to
	 * that port's own files. Asked
	 * when the offer is judged, at each change of the Card row, and again
	 * at Take Them for what is about to be taken: if the answer changed,
	 * share_recv_take takes nothing and the rows are the offer as it is
	 * now. The
	 * launcher answers by its systems: a folder that is a system's and no
	 * system of programs, a BIOS name a system reads, never a program. A
	 * row with one file refused is refused whole (SG_REFUSED). NULL: every
	 * place File Transfer's rules allow, but that a plain item never goes
	 * under bios/ - a BIOS file travels as a game's BIOS row, or as a plain
	 * item only where this says so. */
	bool (*place_ok)(const char *page_path, const char *game);
} share_recv_cfg;

void share_recv_init(const share_recv_cfg *cfg);
/* Listen or not: on while the home shows on a network (the launcher's
 * pass says so each time), off in a game and while File Transfer has its
 * server. `self` is this handheld's name (link_self_name). Off while an
 * offer is asked or its files move does nothing: those go on. */
void share_recv_listen(bool on, const char *self);
/* One pass: datagrams read, the offer's list parsed, sums compared, the
 * stage moved on. `now_ms` is CLOCK_MONOTONIC in ms, the clock this file
 * reads itself. The launcher polls hare (hare_poll) as File Transfer does
 * while share_recv_serving() says so. A share that is over closes by
 * itself: SR_DONE stays SHARE_GONE_MS for the screen to read, then the
 * server is closed as share_recv_close closes it and the handheld listens
 * again, so an end nobody closed never leaves it deaf to the next offer.
 * share_recv_close ends it sooner. */
void share_recv_tick(unsigned now_ms);
bool share_recv_serving(void);
share_recv_stage share_recv_stage_now(void);
/* The address the offer in hand came from, "" with none: for the page to
 * say which way it came, the cable or the network. After share_recv_peer,
 * the address that said. */
const char *share_recv_addr(void);
/* The sender is at `addr` now (a cable pulled and put back the other way
 * round gives its two ends new addresses): the share's own routes take it
 * in place of the old one. The address alone proves nothing: where the one
 * that named the offer is taken at its word, having nothing else to show
 * yet, a request from an address said later is this share's only when it
 * carries the share's token, which the sender has from Take Them on. So an
 * offer still asked when its sender moves is not found again, and is made
 * anew. Files were never taken by address: they need the session the token
 * gave, and go on from the byte kept. */
void share_recv_peer(const char *addr);
/* The offer as the player sees it: who sends, the rows (games, then BIOS
 * files), what it takes and the card's room. Rows `max` at most; the count. */
int  share_recv_rows(char *from, size_t fn, share_row *rows, int max,
                     unsigned long long *take, unsigned long long *free);
/* Two cards (the Card row, my pick): which one it goes to, 0 or 1, from the
 * room each has, and the player's pick */
void share_recv_card(int card);
int  share_recv_card_now(void);
/* The player's answer: Take Them (false when nothing would go, while a sum
 * is still being compared, and when a place it would take to is no place
 * any more: then the rows were judged again), Not Now */
bool share_recv_take(void);
void share_recv_no(void);
/* Stop After This Game, here: the row whose files are coming finishes, no
 * new one starts, and the sender is told (its stage SS_STOPPED, the rest of
 * its rows left). With no row on its way the share is over at once. Then
 * SR_DONE, as when the sender stops. */
void share_recv_stop_after(void);
/* Stop: the share's server closed, its parts deleted (Cancel Now), or the
 * page left after the end. Cancel Now while files move is said to the
 * sender before the server closes: the file on its way ends and its part
 * is deleted at once, the stage is SR_DONE, and share_recv_tick closes the
 * server when the sender has heard it (its stage SS_STOPPED, what was in
 * kept) or is out of reach for SHARE_HELD_MS; a second call closes now. */
void share_recv_close(void);

/* ---- the sending end ------------------------------------------------------- */

typedef enum {
	SS_IDLE,
	SS_LOOKING,    /* Send To: asking who is there */
	SS_OFFERING,   /* the offer named, its list sent */
	SS_ASKING,     /* the other one's player has it */
	SS_MOVING,     /* taken: files going */
	SS_HELD,       /* the other one out of reach: asking again */
	SS_DONE,       /* every file taken is in */
	SS_STOPPED,    /* Stop After This Game, or Cancel Now, here or on the other one: the rest stayed */
	SS_REFUSED,    /* the other one said Not Now */
	SS_FAILED,     /* the other one never answered, or gave up on it (share_fail) */
} share_send_stage;

/* Why a send is SS_FAILED */
typedef enum {
	SFL_NO_ANSWER,  /* nothing came from the other one, or it went */
	SFL_REFUSED,    /* it answered, and not as this version does: it takes no list like this
	                 * one (400), or its answer is none this one knows. Two handhelds of one
	                 * version never do. */
} share_fail;

/* A row's `kind`, `bytes` and `place` are the sender's own guess (new, all of
 * it, the same place) until the other one's player took the offer; from then they are what the other one judged: Already
 * here, Another copy here, No room, the bytes that go, where it landed. */
typedef struct {
	share_send_stage stage;
	share_fail why;                 /* of SS_FAILED */
	char to[SHARE_NAME_MAX];
	int  nrows;
	share_row rows[SHARE_GAMES + 8];
	int  cur;                       /* the row moving, -1 none */
	unsigned long long total, done; /* the bytes of the rows that go, and of them in */
	unsigned rate;                  /* bytes a second, the last few seconds */
} share_send_view;

/* Send To: while on, ask who is there every second (WHO, broadcast and to
 * `also`, an address or NULL: the other one's own network's, 10.42.1.1) */
void share_look(bool on, const char *self, const char *also);
int  share_near_list(share_near *out, int max);
/* A page over Send To (its Details): nobody is asked while it is up, since
 * the list is what asks (share_near_list), and the handhelds that were there
 * are not held to have gone for the time they were not asked */
void share_look_rest(bool on);
/* Where WHO is broadcast: the broadcast address of each IPv4 network this
 * handheld is on - every interface that is up, is not loopback and has one
 * (getifaddrs) - each once. Not 255.255.255.255: Linux sends that out of
 * the default route's interface alone, so a handheld on Wi-Fi with a cable
 * to another one asked on Wi-Fi only. The count, `max` at most. */
int  share_broadcasts(char out[][16], int max);
/* One game to send: its title and key, and its files (sp_list_make's) */
typedef struct {
	const char *title, *folder, *tag, *file;
	const sp_list *files;
} share_game;
/* The BIOS files a game's system reads, found in this card's Bios/: their
 * names under it, for systems.cfg's disc BIOS (folder: the system's) */
typedef struct {
	const char *rel, *abs, *folder;
} share_bios;
/* Send `games` to the handheld at `addr`; false when one is on its way. */
bool share_send(const char *self, const char *to_name, const char *addr, const share_game *games, int ngames,
                const share_bios *bios, int nbios);
/* Why share_send_paths sent nothing */
typedef enum {
	SHN_NONE,       /* it is on its way */
	SHN_BUSY,       /* a send is on its way already */
	SHN_PLACE,      /* a path is no place Share sends from, or is not there */
	SHN_NAME,       /* a name the other card could not keep, or a path too long */
	SHN_TWICE,      /* two of them would land on one name there */
	SHN_MANY,       /* more than an offer holds: SHARE_GAMES items, SHARE_FILES files */
	SHN_EMPTY,      /* no file in them */
	SHN_FAILED,     /* a folder would not be read, or no memory */
} share_refusal;
/* The second card some paths were judged on: another one can be in the slot
 * by the time they are sent, with the same path on it. `on` false where no
 * path is on it; `id` its filesystem's serial (src/card2.h), or the number of
 * cardslot's state for one with none, "" with no card in. */
typedef struct {
	bool on;
	char id[48];
} share_card2;
/* Whether a folder's list, `len` bytes of names each with its zero byte, has
 * `name`, byte for byte: what a step of a path to send is held to */
bool share_list_has(const char *names, size_t len, const char *name);
/* Why these paths would not be sent, by their places and names alone, SHN_NONE
 * when they may go: how many they are, and each one's place, names and way
 * there. No folder that is named is read, only the names in the ones above
 * it, so it answers at once; what is found inside one (a
 * name in it, too many files, none) is share_send_paths' to say. */
share_refusal share_paths_judge(const char *const *paths, int n, share_card2 *card);
/* Send what is at these paths of this card: files and folders, by their
 * places (above). Each is the absolute path of a file or a folder on this
 * card (share_recv_init's folders, or the second card), each step of it open
 * by its mode to user 0 with no capability (src/shareopen.h), and so is all
 * that goes from below it, and each step a name its folder lists, byte for
 * byte (a card of FAT finds Apps by "Apps." too, which is no name there): what is closed is left out. A folder is walked
 * here with no link followed; dot files and dot folders, and anything that
 * is neither a file nor a folder, are left out. Only files go, and a folder
 * is made there on the way to one: a folder with no file in it, given or
 * inside one given, is not. Every path is judged (share_paths_judge) before
 * a folder is read. False when a send is on its way, a path is no
 * place Share sends from, or there is more than an offer holds: `why` (NULL
 * for nobody asks) says which, and nothing was sent. The send is then
 * share_send's: share_send_now, share_send_stop (after this item, or now),
 * share_send_forget. */
bool share_send_paths(const char *self, const char *to_name, const char *addr,
                      const char *const *paths, int n, const share_card2 *card, share_refusal *why);
/* The other one is at `addr` now: the send's next request goes there, the
 * file on its way from the byte kept */
void share_send_addr(const char *addr);
void share_send_now(share_send_view *out);
/* Stop After This Game, or Cancel Now (its part deleted there) */
void share_send_stop(bool now);
/* The send is over and seen: back to idle */
void share_send_forget(void);

#endif
