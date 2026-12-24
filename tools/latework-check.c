/* Work that can wait (src/latework.h): not before the home's first frame,
 * not in the ten seconds after it, not while a game runs nor in the ten
 * seconds after one. The rule alone, against a clock of its own. */
#include "../src/latework.h"

#include <stdio.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

int main(void)
{
	latework l = { 0 };
	unsigned t = 5000;

	ck(!latework_may(&l, 0) && !latework_may(&l, t) && !latework_may(&l, 4000000000u),
	   "nothing runs before the first frame, however long the start takes");
	latework_game(&l, t);
	ck(!l.drawn && !latework_may(&l, t + 60000), "a game's pass before the first frame starts nothing");

	latework_first_frame(&l, t);
	ck(!latework_may(&l, t) && !latework_may(&l, t + 9999), "nor in the ten seconds after the first frame");
	ck(latework_may(&l, t + 10000) && latework_may(&l, t + 3600000), "it runs from ten seconds after it");
	latework_first_frame(&l, t + 8000);
	ck(latework_may(&l, t + 10000), "a later frame does not begin the ten seconds again");

	/* A game from the home at 60 s, its loop's passes until 90 s */
	ck(latework_may(&l, t + 59999), "it runs until a game starts");
	latework_game(&l, t + 60000);
	ck(!latework_may(&l, t + 60000), "a game's first pass stops it at once");
	latework_game(&l, t + 75000);
	ck(!latework_may(&l, t + 75001) && !latework_may(&l, t + 84999), "nothing runs while the game's passes go on");
	latework_game(&l, t + 90000);
	ck(!latework_may(&l, t + 99999) && latework_may(&l, t + 100000),
	   "and it runs again ten seconds after the game's last pass");

	/* The start being over: once, and then for good */
	{
		latework o = { 0 };

		ck(!latework_start_over(&o, 0) && !latework_start_over(&o, 999999), "the start is not over before the first frame");
		latework_first_frame(&o, 1000);
		ck(!latework_start_over(&o, 10999), "nor in the ten seconds after it");
		ck(latework_start_over(&o, 11000), "it is over ten seconds after the first frame");
		latework_game(&o, 20000);
		ck(!latework_may(&o, 20001) && latework_start_over(&o, 20001), "a game holds work back and does not take the start's end back");
		latework_game(&o, 0xfffffff0u);
		ck(latework_start_over(&o, 5), "nor does the clock's wrap");
	}
	{
		latework g = { 0 };

		latework_first_frame(&g, 1000);
		latework_game(&g, 3000);            /* a game opened three seconds after the home */
		latework_game(&g, 60000);
		ck(!latework_start_over(&g, 69999) && latework_start_over(&g, 70000),
		   "a game opened in the first ten seconds: the start is over ten seconds after the game");
	}

	/* The clock wraps after 49 days: the first frame just before the wrap */
	{
		latework w = { 0 };
		unsigned near = 0xffffff00u;

		latework_first_frame(&w, near);
		ck(!latework_may(&w, near + 9999u) && latework_may(&w, near + 10000u) && latework_may(&w, 20000u),
		   "the clock's wrap changes nothing");
	}

	if (fails) { printf("FAIL: %d of work that can wait\n", fails); return 1; }
	printf("ok: work that can wait keeps to its rule\n");
	return 0;
}
