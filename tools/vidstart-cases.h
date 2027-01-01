/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional player cases for vidstart-check.c. All files are local. */
static void player_seek(const char *path, int audio, int want_track, int seek_ms)
{
	start_tracks(path, 13.5, false, audio, -1);
	bool ok = sound(10);
	pthread_mutex_lock(&S.mu);
	const int track = S.heard_si;
	pthread_mutex_unlock(&S.mu);
	const int seek = atomic_load(&packet_seek_ms), picture = atomic_load(&ready_ms);

	CHECK(ok && track == want_track && seek == seek_ms && abs(picture - 13500) <= 17,
	      "PLAY track %d: packet seek %d ms, picture %d ms", track, seek, picture);
}

static void caption_play(const char *path, int audio, int stream)
{
	vid_sub line;
	sub_list cues = { 0 };
	char words[SUB_TEXT];
	const double start = audio < 0 ? 0 : .5, end = audio < 0 ? .75 : 1.75;
	const double later = audio < 0 ? 1 : 2;

	while (vid_sub_take(&line)) { }
	start_tracks(path, 0, false, audio, stream);
	bool ok = sound(10);
	int first = atomic_load(&ready_ms);
	CHECK(ok && first == (audio < 0 ? 0 : 1000), "first picture on track %d at %d ms", audio, first);
	const double until = mono() + 5;
	while (ok && mono() < until) {
		if (vid_sub_take(&line)) {
			if (line.stream != stream || strcmp(path, line.path)) continue;
			printf("     %s at %.3f for %.3f\n", line.text, line.at, line.dur);
			/* Same absolute end as vidsubs_said in the launcher. */
			subs_put(&cues, line.at, line.dur > 0 ? line.at + line.dur : 0, line.text);
			if (!strcmp(line.text, "After")) break;
		} else {
			struct pollfd fd = { .fd = g_wake[0], .events = POLLIN };
			unsigned char buf[128];
			if (poll(&fd, 1, 20) > 0) (void)read(fd.fd, buf, sizeof buf);
		}
	}
	CHECK(cues.n == 2 && !subs_at(&cues, start - .01, words, sizeof words) &&
	      subs_at(&cues, start, words, sizeof words) && !strcmp(words, "Across") &&
	      subs_at(&cues, end - .01, words, sizeof words) && !strcmp(words, "Across") &&
	      !subs_at(&cues, end + .01, words, sizeof words), "opening cue from %.2f to %.2f", start, end);
	CHECK(subs_at(&cues, later + .01, words, sizeof words) && !strcmp(words, "After") &&
	      !subs_at(&cues, later + .51, words, sizeof words), "second cue at %.2f", later);
	subs_free(&cues);
}

static void interrupt_play(const char *film, const char *song, bool stall, bool replace)
{
	atomic_store(&blocked, stall);
	begin(film, 13.5, false);
	/* On its way from the keyframe to its place: pictures decoded, and
	 * none of them out */
	const int from = atomic_load(&received);
	const double deadline = mono() + 3;
	while (mono() < deadline && !(stall ? far_waits() : atomic_load(&received) > from + 2)) {
		struct pollfd fd = { .fd = g_wake[0], .events = POLLIN };
		unsigned char buf[128];
		if (poll(&fd, 1, 10) > 0) (void)read(fd.fd, buf, sizeof buf);
	}
	CHECK(!atomic_load(&g_given) && __atomic_load_n(&g_shm->serial, __ATOMIC_ACQUIRE) == g_was &&
	      (stall ? far_waits() : atomic_load(&received) > from + 2),
	      "still waiting for picture during %s", stall ? "blocked read" : "preroll");
	if (replace) {
		qcmd q = { .c = C_PLAY, .speed = 1, .sound = -1, .subs = -1, .play = 42 };
		snprintf(q.path, sizeof q.path, "%s", song);
		send_cmd(&q);
		const bool ok = sound(3);
		pthread_mutex_lock(&S.mu);
		CHECK(ok && S.play == 42 && !strcmp(S.path, song), "replacement PLAY produces sound");
		pthread_mutex_unlock(&S.mu);
	}
	CHECK(stop_player() && !far_waits() && (replace || !atomic_load(&g_given)), "STOP ends the wait");
	atomic_store(&blocked, 0);
}

/* A jump before the first picture, forward and back: the sound is at the new
 * place at once, and the first picture shown is that place's. */
static void jump_while_opening(const char *film, double to)
{
	const double deadline = mono() + 10;

	atomic_store(&resume_probe, 1);
	begin(film, 13.5, false);
	const int from = atomic_load(&received);
	while (mono() < deadline && atomic_load(&received) < from + 3) usleep(2000);
	CHECK(!atomic_load(&shown_n) && !atomic_load(&g_given), "no picture yet as the jump to %.1f comes", to);
	send_cmd(&(qcmd){ .c = C_SEEK, .at = to });
	const bool ok = sound(10) && wait_for_output(&shown_n, 10);
	atomic_store(&resume_probe, 0);
	CHECK(ok && abs(atomic_load(&shown_ms[0]) - (int)lround(to * 1000)) <= 17,
	      "a jump to %.1f as it opens: the first picture shown is at %d ms", to, ok ? atomic_load(&shown_ms[0]) : -1);
}

/* Its pictures end at 8 s, and its sound goes on to 20. From a place between
 * the two the last picture stands, shown once as the sound goes on. */
static void pictures_over(const char *film)
{
	begin(film, 13.5, false);
	const bool ok = sound(10) && wait_for_output(&shown_n, 10);
	usleep(300000);
	const int n = atomic_load(&shown_n), at = ok ? atomic_load(&shown_ms[0]) : -1;
	CHECK(ok && n == 1 && at > 7900 && at < 8000, "past its pictures' end: %d shown, at %d ms", n, at);
}

static void check_player_cases(char **paths)
{
	jump_while_opening(paths[1], 14.5);
	jump_while_opening(paths[1], 5);
	pictures_over(paths[10]);
	player_seek(paths[4], -1, -1, 14500);
	player_seek(paths[6], -1, -1, 13500);
	player_seek(paths[5], -1, 1, 13500);
	player_seek(paths[8], 2, 2, 13500);
	player_seek(paths[9], -1, -1, 14500);
	caption_play(paths[7], -1, 1);
	caption_play(paths[8], 2, 3);

	/* Past the last picture: the player falls back to zero. The first
	 * output must belong to the new start, not the failed seek. */
	begin(paths[4], 25, false);
	bool ok = sound(10);
	CHECK(ok && atomic_load(&first_pts_ms) >= 0 && atomic_load(&first_pts_ms) <= 100,
	      "past EOF restarts with a picture from zero, got %d ms", atomic_load(&first_pts_ms));
	CHECK(atomic_load(&shown_ms[0]) <= 17, "and it is the first one shown, got %d ms", atomic_load(&shown_ms[0]));

	/* A second, fast restart can evaluate later pictures before the
	 * first write updates the sound clock. */
	CHECK(stop_player(), "stop before fast restart");
	atomic_store(&restart_probe, 1);
	begin(paths[4], 25, false);
	ok = sound(10);
	CHECK(ok && atomic_load(&second_done) && second_clock == 0 && second_shown &&
	      fabs(second_pts - 1.0 / 30) < .001,
	      "restart second picture: clock %.3f, shown %d, latest %.3f", second_clock, second_shown, second_pts);
	CHECK(ok && wait_for_output(&next_shown, 3), "pictures continue after the first write");
	atomic_store(&restart_probe, 0);
	interrupt_play(paths[1], paths[2], false, false);
	interrupt_play(paths[1], paths[2], false, true);
	const int fd = open(FAR_PATH, O_CREAT | O_EXCL | O_RDWR, 0600);
	CHECK(fd >= 0, "private local read window");
	if (fd >= 0) {
		far_head h = { .magic = FAR_MAGIC, .version = FAR_VERSION, .id = 7, .state = FAR_OPEN };
		bool made = ftruncate(fd, FAR_HEAD + (off_t)FAR_SLOTS * FAR_BLOCK) == 0 &&
		            write(fd, &h, sizeof h) == (ssize_t)sizeof h;
		close(fd);
		CHECK(made, "empty window ready");
		if (made) {
			interrupt_play(paths[1], paths[2], true, false);
			interrupt_play(paths[1], paths[2], true, true);
		}
		unlink(FAR_PATH);
	}
}
