/* SPDX-License-Identifier: MPL-2.0 */
/* BREAK KAP FM-1's grain cloud (PRD A-85): a sample read as many short, overlapping grains, each with a smooth
 * window: frozen on a spot, spread round it (SCATTER), the spot walking on (DRIFT), the grains as long as SIZE and as
 * thick and rough as TEXTURE. A white key in CLOUD mode plays one (brk.c). No platform code, nothing of brk's but its
 * maths: a sample as int16 PCM in, a sample out, so it can serve elsewhere (the plugin, a device of its own). */
#pragma once
#include <stdint.h>

#define GRAIN_N 12u                      /* grains at most at once */

/* the cloud's sound: four 0..100 settings (a word) */
typedef struct {
    uint8_t size;                        /* the grains' length: 10 ms .. 500 ms */
    uint8_t scatter;                     /* how far round the spot they start: none .. the whole zone */
    uint8_t drift;                       /* the spot's walk through the zone: still .. as fast as the sample plays */
    uint8_t texture;                     /* sparse and clean .. thick (12 at once), then detuned and some backwards */
} grain_set_t;

typedef struct {
    float pos, inc;                      /* where it reads (samples), and how fast (backwards: < 0) */
    float age, len;                      /* samples played, of len */
} grain_one_t;

typedef struct {
    grain_one_t g[GRAIN_N];
    uint32_t on;                         /* bit n: grain n sounds */
    float head;                          /* the spot (samples from the zone's start) */
    float spawn;                         /* samples to the next grain */
    float amp, amp_to;                   /* the cloud's own fade */
    uint32_t rng;
} grain_cloud_t;

/* where and how: the zone (from lo, w samples of the sample, round its end), the spot's start (in the zone), the
 * rate (the sample's samples per output sample: its own rate over the output's, times the pitch) */
typedef struct {
    const int16_t *pcm;
    uint32_t len;
    float lo, w;
    float rate;
    grain_set_t s;
} grain_src_t;

void grain_start(grain_cloud_t *c, float at);       /* the cloud on, its spot at `at` (in the zone), fading in */
void grain_stop(grain_cloud_t *c);                  /* fading out (its grains end their windows) */
int grain_active(const grain_cloud_t *c);
float grain_where(const grain_cloud_t *c, uint32_t k);   /* grain k's read position, -1 silent (the screen) */
float grain_tick(grain_cloud_t *c, const grain_src_t *src);   /* one output sample, in the PCM's scale */
