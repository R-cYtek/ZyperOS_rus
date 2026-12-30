/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef DIATOM_MIXGAME_H
#define DIATOM_MIXGAME_H

/* A handheld's port in a session with one output for the game and the music
 * (ZyperOS's src/mixbus.h). The game has one input there. The volume's pop
 * has one of its own beside it, an interface sound's: it says how loud the
 * sound is now, and must be heard over a song with the game's level at 0,
 * and never be boosted with the game.
 *
 * Under a lock, all of it: a core can push its sound from a thread of its
 * own, while the launcher's line that there is another worker has the main
 * thread put a new ring in the place of the old one. */

#include "../../src/mixbus.h"

#include <pthread.h>

typedef struct {
	pthread_mutex_t mx;
	mix_client game, pop;
	float      headroom;    /* the codec's, 1 none */
} mix_game;

#define MIX_GAME_NONE { .mx = PTHREAD_MUTEX_INITIALIZER }

/* Connected, or connected again where the worker it had has ended. False
 * when there is none to connect to. */
static inline bool mixgame_join(mix_game *m, float headroom)
{
	bool ok;

	pthread_mutex_lock(&m->mx);
	m->headroom = headroom;
	if (m->game.q && mix_lost(&m->game)) mix_leave(&m->game, false);
	ok = mix_join_gain(&m->game, MIX_GAME, headroom);
	pthread_mutex_unlock(&m->mx);
	return ok;
}

/* The launcher states the device again after it started another worker */
static inline bool mixgame_there(mix_game *m)
{
	bool there;

	pthread_mutex_lock(&m->mx);
	there = m->game.q && !mix_lost(&m->game);
	pthread_mutex_unlock(&m->mx);
	return there;
}

static inline void mixgame_leave(mix_game *m)
{
	pthread_mutex_lock(&m->mx);
	mix_leave(&m->game, false);
	mix_leave(&m->pop, false);
	pthread_mutex_unlock(&m->mx);
}

/* The game's sound: how much of it was taken, none with no connection */
static inline size_t mixgame_write(mix_game *m, const int16_t *frames, size_t n)
{
	pthread_mutex_lock(&m->mx);
	n = m->game.q && frames && n ? mix_write(&m->game, frames, n) : 0;
	pthread_mutex_unlock(&m->mx);
	return n;
}

static inline size_t mixgame_queued(mix_game *m)
{
	size_t n;

	pthread_mutex_lock(&m->mx);
	n = m->game.q ? mix_queued(&m->game) : 0;
	pthread_mutex_unlock(&m->mx);
	return n;
}

static inline void mixgame_discard(mix_game *m)
{
	pthread_mutex_lock(&m->mx);
	if (m->game.q) mix_discard(&m->game);
	pthread_mutex_unlock(&m->mx);
}

static inline void mixgame_boost(mix_game *m, int db)
{
	pthread_mutex_lock(&m->mx);
	mix_boost(&m->game, db);
	pthread_mutex_unlock(&m->mx);
}

/* `n` frames of `mono` as one sound, in place of one still playing */
static inline bool mixgame_pop(mix_game *m, const int16_t *mono, size_t n, float left, float right)
{
	static int16_t pcm[2 * MIX_CAP];
	bool ours;
	size_t i;

	pthread_mutex_lock(&m->mx);
	ours = m->game.q != NULL;
	if (ours && m->pop.q && mix_lost(&m->pop)) mix_leave(&m->pop, false);
	/* No output: no pop, and none in the game's sound either */
	if (ours && mix_join_gain(&m->pop, MIX_UI, m->headroom)) {
		if (n > MIX_CAP) n = MIX_CAP;
		for (i = 0; i < n; i++) {
			pcm[2 * i]     = (int16_t)((float)mono[i] * left);
			pcm[2 * i + 1] = (int16_t)((float)mono[i] * right);
		}
		mix_discard(&m->pop);
		mix_write(&m->pop, pcm, n);
	}
	pthread_mutex_unlock(&m->mx);
	return ours;
}

#endif
