/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MP4D_TURN_H
#define MP4D_TURN_H

#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <libavcodec/avcodec.h>
#include <libavutil/display.h>

/* The turn the file asks for, in clockwise quarters (mpf_head.turn), for
 * the player and its cover alike. FFmpeg gives it the other way round,
 * counter-clockwise from -180 to 180. One between two quarters, which no
 * camera makes, is the nearer. */
static inline bool turn_matrix(const uint8_t *data, size_t size, uint32_t *turn)
{
	if (!data || size < 9 * sizeof(int32_t)) return false;
	const double deg = av_display_rotation_get((const int32_t *)data);

	if (!isfinite(deg)) return false;
	*turn = (uint32_t)((lround(-deg / 90) + 4) % 4);
	return true;
}

/* A valid stream matrix wins, including an explicit zero. With no
 * stream matrix, H.264 can carry orientation on a decoded keyframe.
 * Keep that turn for following frames until another matrix replaces it. */
static inline bool turn_stream(const AVCodecParameters *p, uint32_t *turn)
{
	const AVPacketSideData *m = av_packet_side_data_get(p->coded_side_data, p->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);

	return m && turn_matrix(m->data, m->size, turn);
}

static inline void turn_picture(const AVFrame *f, uint32_t *turn)
{
	const AVFrameSideData *m = av_frame_get_side_data(f, AV_FRAME_DATA_DISPLAYMATRIX);

	if (m) turn_matrix(m->data, m->size, turn);
}

#endif
