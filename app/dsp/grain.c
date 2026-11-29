/* SPDX-License-Identifier: MPL-2.0 */
/* BREAK KAP FM-1's grain cloud (grain.h). */
#include "grain.h"
#include "brk_math.h"

#define CLOUD_FADE 0.0005f               /* the cloud's fade a sample: ~45 ms */

void grain_start(grain_cloud_t *c, float at)
{
    if (!c->rng)
        c->rng = 0x6A09E667u;
    if (c->amp <= 0.0f) {                /* (sounding still: it goes on from where it is) */
        c->head = at;
        c->spawn = 0.0f;
    }
    c->amp_to = 1.0f;
}

void grain_stop(grain_cloud_t *c) { c->amp_to = 0.0f; }

int grain_active(const grain_cloud_t *c) { return c->amp > 0.0f || c->amp_to > 0.0f || c->on; }

static inline float rd(const grain_src_t *s, float p)   /* the sample at p (linear, round the end) */
{
    uint32_t i, j;
    float f;
    if (p < 0.0f)
        p += (float)s->len;
    i = (uint32_t)p;
    f = p - (float)i;
    if (i >= s->len)
        i %= s->len;
    j = i + 1u < s->len ? i + 1u : 0u;
    return (float)s->pcm[i] + ((float)s->pcm[j] - (float)s->pcm[i]) * f;
}

float grain_tick(grain_cloud_t *c, const grain_src_t *s)
{
    float x = 0.0f, size, tex, dens, rough, olap, n_on = 0.0f;
    uint32_t k;
    if (!s->pcm || s->len < 64u || s->w < 32.0f)
        return 0.0f;
    if (c->amp < c->amp_to) {
        c->amp += CLOUD_FADE;
        if (c->amp > c->amp_to)
            c->amp = c->amp_to;
    } else if (c->amp > c->amp_to) {
        c->amp -= CLOUD_FADE;
        if (c->amp < 0.0f)
            c->amp = 0.0f;
    }
    size = 441.0f * brk_exp2f((float)s->s.size * (5.644f / 100.0f));   /* 10 ms * 50^(size/100) */
    tex = (float)s->s.texture * 0.01f;
    dens = tex < 0.5f ? tex * 2.0f : 1.0f;                     /* the first half: thicker */
    rough = tex > 0.5f ? (tex - 0.5f) * 2.0f : 0.0f;           /* the second: rougher */
    olap = 1.0f + dens * 7.0f;                                 /* grains overlapping: 1 .. 8 */
    /* the spot walks through the zone (DRIFT, squared: fine at the bottom), round it */
    {
        float d = (float)s->s.drift * 0.01f;
        c->head += d * d * s->rate;
        while (c->head >= s->w)
            c->head -= s->w;
        if (c->head < 0.0f)
            c->head = 0.0f;
    }
    /* a new grain when it is time (the cloud on): a free one, round the spot */
    c->spawn -= 1.0f;
    if (c->spawn <= 0.0f && c->amp_to > 0.0f) {
        float r = brk_randf(&c->rng);
        c->spawn += size / olap * (0.7f + 0.6f * r);           /* (uneven, or it hums at the rate) */
        for (k = 0; k < GRAIN_N; k++)
            if (!(c->on >> k & 1u))
                break;
        if (k < GRAIN_N) {
            grain_one_t *g = &c->g[k];
            float off = ((float)s->s.scatter * 0.01f) * s->w * (brk_randf(&c->rng) - 0.5f), p, st;
            p = s->lo + c->head + off;
            while (p >= (float)s->len)
                p -= (float)s->len;
            while (p < 0.0f)
                p += (float)s->len;
            st = 0.0f;                                         /* rough: up to +-7 semitones, a fifth of them an octave */
            if (rough > 0.0f) {
                float q = brk_randf(&c->rng);
                st = (brk_randf(&c->rng) * 2.0f - 1.0f) * 7.0f * rough;
                if (q < 0.2f * rough)
                    st = q < 0.1f * rough ? 12.0f : -12.0f;
            }
            g->pos = p;
            g->inc = s->rate * brk_exp2f(st * (1.0f / 12.0f));
            if (rough > 0.0f && brk_randf(&c->rng) < 0.3f * rough)
                g->inc = -g->inc;                              /* some backwards */
            g->age = 0.0f;
            g->len = size;
            c->on |= 1u << k;
        }
    }
    for (k = 0; k < GRAIN_N; k++) {
        grain_one_t *g = &c->g[k];
        float ph, w;
        if (!(c->on >> k & 1u))
            continue;
        ph = g->age / g->len;
        w = ph * (1.0f - ph) * 4.0f;                           /* a smooth hump, 0 at both feet */
        x += rd(s, g->pos) * w * w;
        n_on += 1.0f;
        g->pos += g->inc;
        if (g->pos >= (float)s->len)
            g->pos -= (float)s->len;
        else if (g->pos < 0.0f)
            g->pos += (float)s->len;
        g->age += 1.0f;
        if (g->age >= g->len)
            c->on &= ~(1u << k);
    }
    if (c->amp <= 0.0f && c->amp_to <= 0.0f)
        c->on = 0u;                                            /* faded out: the rest let go */
    /* (each window squared sums to ~0.53 of a grain: the level held as they thicken) */
    return x * c->amp * (1.9f / (1.0f + 0.53f * (olap - 1.0f)));
}

float grain_where(const grain_cloud_t *c, uint32_t k) { return k < GRAIN_N && (c->on >> k & 1u) ? c->g[k].pos : -1.0f; }
