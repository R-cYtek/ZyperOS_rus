/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MP4D_TURN_H
#define MP4D_TURN_H

#include <math.h>
#include <stdint.h>
#include <libavcodec/avcodec.h>
#include <libavutil/display.h>

/* The turn the file asks for, in clockwise quarters (mpf_head.turn), for
 * the player and its cover alike. FFmpeg gives it the other way round,
 * counter-clockwise from -180 to 180. One between two quarters, which no
 * camera makes, is the nearer. */
static inline uint32_t turn_of(const AVCodecParameters *p)
{
	const AVPacketSideData *m = av_packet_side_data_get(p->coded_side_data, p->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
	double deg;

	if (!m || m->size < 9 * sizeof(int32_t)) return 0;
	deg = av_display_rotation_get((const int32_t *)m->data);
	return isnan(deg) ? 0 : (uint32_t)((lround(-deg / 90) + 4) % 4);
}

#endif
