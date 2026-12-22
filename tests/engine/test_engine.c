/* SPDX-License-Identifier: MPL-2.0 */
/* CHOPPAH engine tests: the break engine, the effects and the ADPCM decoder on a computer, with plain gcc.
 * Writes WAV files of a few renders to OUTDIR to listen to.   tests/engine/run.sh */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "adpcm.h"
#include "brk.h"
#include "brk_fx.h"
#include "brk_synth.h"
#include "kick.h"
#include "perc.h"

#define RATE 22050u
#define BPM 136.9f
#define BLOCK 256u

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

static int16_t pcm[200000];
static brk_break_t brk;
static const char *outdir = ".";

static void fresh(uint32_t bars)
{
    brk_init();
    brk_synth_break(pcm, RATE, BPM, bars, &brk);
    brk_set_break(&brk);
    brk_tempo(BPM);
    brk_pitch(0.0f);
    brk_swing(0.5f);
    brk_snap(1.0f);                      /* (keys at the next step: a slice is a step on these 1-bar breaks) */
    brk_seed(1u);
    {
        uint32_t p;
        for (p = 0; p < BRK_NPADS; p++)
            brk_pad((int)p, 0);
    }
}

/* renders n frames in blocks; slices[]: the slice sounding at the start of each step seen (may be 0) */
static float render(float *out, uint32_t n, int32_t *steps_seen, int32_t *slices, uint32_t max)
{
    uint32_t i = 0, k = 0;
    int32_t last_step = -2;
    float peak = 0.0f;
    while (i < n) {
        uint32_t m = n - i < BLOCK ? n - i : BLOCK, j;
        brk_status_t st;
        brk_render(out + i, m);
        brk_status(&st);
        if (slices && st.step != last_step && k < max) {
            slices[k++] = st.slice;
            last_step = st.step;
        }
        for (j = 0; j < m; j++)
            if (fabsf(out[i + j]) > peak)
                peak = fabsf(out[i + j]);
        i += m;
    }
    if (steps_seen)
        *steps_seen = (int32_t)k;
    return peak;
}

static void wav(const char *name, const float *l, const float *r, uint32_t n)
{
    char path[512];
    FILE *f;
    uint32_t i, bytes = n * 4u, v;
    snprintf(path, sizeof path, "%s/%s", outdir, name);
    if (!(f = fopen(path, "wb")))
        return;
    fwrite("RIFF", 1, 4, f);
    v = 36u + bytes; fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    v = 16u; fwrite(&v, 4, 1, f);
    { uint16_t a = 1, c = 2; fwrite(&a, 2, 1, f); fwrite(&c, 2, 1, f); }
    v = BRK_SR; fwrite(&v, 4, 1, f);
    v = BRK_SR * 4u; fwrite(&v, 4, 1, f);
    { uint16_t a = 4, b = 16; fwrite(&a, 2, 1, f); fwrite(&b, 2, 1, f); }
    fwrite("data", 1, 4, f);
    fwrite(&bytes, 4, 1, f);
    for (i = 0; i < n; i++) {
        int16_t s[2] = {(int16_t)(l[i] * 32000.0f), (int16_t)((r ? r[i] : l[i]) * 32000.0f)};
        fwrite(s, 2, 2, f);
    }
    fclose(f);
}

static float buf[BRK_SR * 30u], bl[BRK_SR * 30u], br[BRK_SR * 30u];

static void test_straight(void)
{
    int32_t seen, sl[64], i, ok = 1;
    uint32_t bar = (uint32_t)(BRK_SR * 60.0f / BPM * 4.0f);
    fresh(1);
    brk_play(1);
    render(buf, bar, &seen, sl, 64);
    /* each step is about 19 blocks long, so every step is seen and the loop plays its slices in order */
    CHECK(seen >= 16, "steps seen %d", seen);
    for (i = 0; i < 16 && i < seen; i++)
        if (sl[i] != i)
            ok = 0;
    CHECK(ok, "straight loop plays slices 0..15 in order");
    wav("straight.wav", buf, 0, bar);
}

/* slices in order are the record as it is: markers moved onto the hits (off the grid, as --transients makes them)
 * play exactly what markers on the grid play, one voice running on, no jump, no hit twice */
static float ref_buf[BRK_SR * 4u];
static void test_in_order(void)
{
    uint32_t bar = (uint32_t)(BRK_SR * 60.0f / BPM * 4.0f), i, len, sixteenth;
    float worst = 0.0f;
    int32_t seen, sl[64], ok = 1;
    fresh(1);
    brk_play(1);
    render(ref_buf, 2u * bar, 0, 0, 0);
    fresh(1);
    len = brk.len;
    sixteenth = len / 16u;
    brk.slice[3] += sixteenth * 2u / 5u;   /* a hit late */
    brk.slice[6] -= sixteenth * 3u / 5u;   /* a hit early */
    brk.slice[11] += sixteenth / 4u;
    brk_set_break(&brk);
    brk_play(1);
    render(buf, 2u * bar, &seen, sl, 64);
    for (i = 0; i < 2u * bar; i++)
        if (fabsf(buf[i] - ref_buf[i]) > worst)
            worst = fabsf(buf[i] - ref_buf[i]);
    CHECK(worst < 1e-4f, "slices in order with markers off the grid play as on it (worst %g)", (double)worst);
    for (i = 0; i < 16 && (int32_t)i < seen; i++)
        if (sl[i] != (int32_t)i)
            ok = 0;
    CHECK(ok, "the slices still count 0..15 in order");
    brk_play(0);
}

static void test_tempo_accuracy(void)
{
    /* 64 bars at 174 BPM: the 1024th step starts within 1 sample of where it should */
    uint32_t n = 0, steps = 0, target = 64u * 16u;
    double expect = (double)BRK_SR * 60.0 / (174.0 * 4.0) * target;
    int32_t last = -1;
    brk_status_t st;
    fresh(1);
    brk_tempo(174.0f);
    brk_play(1);
    while (steps < target + 1u) {        /* one frame at a time: the exact sample a step starts */
        brk_render(buf, 1);
        brk_status(&st);
        if (st.step != last) {
            last = st.step;
            if (steps == target)
                break;
            steps++;
        }
        n++;
    }
    CHECK(fabs((double)n - expect) <= 1.0, "step %u at sample %u, expected %.1f", target, n, expect);
}

static void test_free_play(void)
{
    float peak;
    fresh(1);
    brk_play(0);
    render(buf, BLOCK, 0, 0, 0);
    CHECK(render(buf, BLOCK, 0, 0, 0) == 0.0f, "stopped and untouched: silence");
    brk_key(4, 1);
    peak = render(buf, BLOCK, 0, 0, 0);
    CHECK(peak > 0.05f, "free play sounds in the first block (peak %.3f)", peak);
    CHECK(fabsf(buf[0]) < 0.05f, "and fades in (first sample %.3f)", buf[0]);
    brk_key(4, 0);
}

static void test_quantised_key(void)
{
    int32_t seen, sl[8];
    uint32_t half_step = brk_step_len_samples() / 2u;
    fresh(1);
    brk_play(1);
    render(buf, half_step, 0, 0, 0); /* in the middle of step 0 */
    brk_key(9, 1);
    brk_key(9, 0);                       /* a tap */
    render(buf, brk_step_len_samples() * 2u, &seen, sl, 8);
    CHECK(seen >= 2 && sl[1] == 9, "a tap plays at the next step (got %d)", seen >= 2 ? sl[1] : -9);
    CHECK(seen >= 3 && sl[2] == 2, "then the loop goes on (got %d)", seen >= 3 ? sl[2] : -9);
}

static void test_hold_loops(void)
{
    int32_t seen, sl[8], i, ok = 1;
    fresh(1);
    brk_play(1);
    brk_key(3, 1);
    render(buf, brk_step_len_samples() * 5u, &seen, sl, 8);
    for (i = 1; i < seen; i++)
        if (sl[i] != 3)
            ok = 0;
    CHECK(ok && seen >= 4, "a held key plays its slice at every step");
    brk_key(3, 0);
}

static void test_generator(void)
{
    int32_t seen, a[64], b[64], i, same = 1, differ = 0;
    brk_gen_t g = {0.0f, 0.0f, 0.0f, 0.0f, 0};
    uint32_t bars4 = brk_step_len_samples() * 64u;
    fresh(1);
    brk_gen(&g);
    brk_play(1);
    render(buf, bars4, &seen, a, 64);
    for (i = 0; i < seen; i++)
        if (a[i] != i % 16)
            same = 0;
    CHECK(same, "complexity 0 is the straight loop");
    g.complexity = 0.8f;
    g.anchor = 0.0f;
    fresh(1);
    brk_gen(&g);
    brk_seed(42u);
    brk_play(1);
    render(buf, bars4, &seen, a, 64);
    fresh(1);
    brk_gen(&g);
    brk_seed(42u);
    brk_play(1);
    render(buf, bars4, &seen, b, 64);
    for (i = 0; i < seen; i++) {
        if (a[i] != b[i])
            same = 0;
        if (a[i] != i % 16)
            differ++;
    }
    CHECK(same, "the same seed gives the same variation");
    CHECK(differ > 16, "complexity 0.8 rearranges the loop (%d of %d steps moved)", differ, seen);
    wav("generator.wav", buf, 0, bars4);
}

static void test_pads(void)
{
    int32_t seen, sl[16], i, ok = 1;
    float peak;
    /* a roll keeps the slice it caught while the sequencer counts on */
    fresh(1);
    brk_play(1);
    render(buf, brk_step_len_samples() * 3u + 10u, 0, 0, 0);
    brk_pad(PAD_ROLL16, 1);
    render(buf, brk_step_len_samples() * 6u, &seen, sl, 16);
    /* pressed during step 3, the roll is quantised: it catches step 4's slice and repeats it */
    for (i = 2; i < seen; i++)
        if (sl[i] != sl[1])
            ok = 0;
    CHECK(ok && sl[1] == 4, "ROLL catches the next step's slice and holds it (%d)", sl[1]);
    brk_pad(PAD_ROLL16, 0);
    render(buf, brk_step_len_samples() * 2u, &seen, sl, 16);
    CHECK(seen >= 2 && sl[1] == (int32_t)((3u + 6u + 1u) % 16u), "and rejoins in phase (got %d)", sl[1]);
    /* a tape stop is silent after a beat */
    fresh(1);
    brk_play(1);
    render(buf, brk_step_len_samples() * 2u, 0, 0, 0);
    brk_pad(PAD_TAPESTOP, 1);
    render(buf, brk_step_len_samples() * 4u + 64u, 0, 0, 0);
    peak = render(buf, BLOCK, 0, 0, 0);
    CHECK(peak < 0.01f, "TAPE STOP: silent after a beat (peak %.3f)", peak);
    brk_pad(PAD_TAPESTOP, 0);
    peak = render(buf, brk_step_len_samples() * 3u, 0, 0, 0);
    CHECK(peak > 0.05f, "and back on release (peak %.3f)", peak);
    /* the mangled bounce, for the ears */
    {
        uint32_t s = brk_step_len_samples(), at = 0;
        fresh(1);
        brk_play(1);
        at += 16u * s; render(buf, 16u * s, 0, 0, 0);
        brk_pad(PAD_ROLL32, 1); render(buf + at, 4u * s, 0, 0, 0); at += 4u * s; brk_pad(PAD_ROLL32, 0);
        render(buf + at, 4u * s, 0, 0, 0); at += 4u * s;
        brk_pad(PAD_REVERSE, 1); render(buf + at, 4u * s, 0, 0, 0); at += 4u * s; brk_pad(PAD_REVERSE, 0);
        render(buf + at, 4u * s, 0, 0, 0); at += 4u * s;
        brk_pad(PAD_TAPESTOP, 1); render(buf + at, 8u * s, 0, 0, 0); at += 8u * s; brk_pad(PAD_TAPESTOP, 0);
        render(buf + at, 8u * s, 0, 0, 0); at += 8u * s;
        brk_pad(PAD_HALF, 1); render(buf + at, 8u * s, 0, 0, 0); at += 8u * s; brk_pad(PAD_HALF, 0);
        brk_pad(PAD_GATE, 1); render(buf + at, 8u * s, 0, 0, 0); at += 8u * s; brk_pad(PAD_GATE, 0);
        wav("pads.wav", buf, 0, at);
    }
}

static void fx_run(const brk_fx_t *p, uint32_t n)
{
    uint32_t i;
    brk_fx_init();
    brk_fx_set(p);
    for (i = 0; i < n; i += BLOCK)
        brk_fx_process(buf + i, 0, 0, 0, 0, bl + i, br + i, n - i < BLOCK ? n - i : BLOCK, 0u);
}

static void test_fx(void)
{
    brk_fx_t p;
    uint32_t n = brk_step_len_samples() * 32u, i, ok = 1, t, silent = 0, same = 1;
    float peak, diff = 0.0f;
    static float ref[BRK_SR * 2u];
    fresh(1);
    brk_play(1);
    render(buf, n, 0, 0, 0);
    for (t = 1; t <= BRK_NFXT; t++) {    /* each effect alone in slot 1, then the default chain all on */
        brk_fx_defaults(&p);
        if (t < BRK_NFXT) {
            brk_fx_slot_defaults(&p.slot[0], (int)t);
            p.slot[0].on = 1u;
        } else
            for (i = 0; i < BRK_FX_SLOTS; i++)
                p.slot[i].on = 1u;
        fx_run(&p, n);
        for (i = 0, peak = 0.0f; i < n; i++) {
            if (!(fabsf(bl[i]) <= 1.0f) || !(fabsf(br[i]) <= 1.0f))
                ok = 0;
            if (fabsf(bl[i]) > peak)
                peak = fabsf(bl[i]);
        }
        if (peak < 0.01f)
            silent |= 1u << t;
        if (t == BRK_NFXT)
            wav("fx_chain.wav", bl, br, n);
    }
    CHECK(ok, "FX output stays finite and inside -1..1, every effect");
    CHECK(!silent, "no effect silences the break (mask %x)", silent);
    /* the order matters: DRIVE then a low-pass is not a low-pass then DRIVE */
    brk_fx_defaults(&p);
    brk_fx_slot_defaults(&p.slot[0], FXT_DRIVE);
    brk_fx_slot_defaults(&p.slot[1], FXT_FILTER);
    p.slot[0].p[0] = 1.0f;
    p.slot[0].on = p.slot[1].on = 1u;
    fx_run(&p, BRK_SR);
    for (i = 0; i < BRK_SR; i++)
        ref[i] = bl[i];
    p.slot[0] = p.slot[1];
    brk_fx_slot_defaults(&p.slot[1], FXT_DRIVE);
    p.slot[1].p[0] = 1.0f;
    p.slot[1].on = 1u;
    fx_run(&p, BRK_SR);
    for (i = 0; i < BRK_SR; i++)
        diff += fabsf(bl[i] - ref[i]);
    CHECK(diff / (float)BRK_SR > 0.003f, "the chain's order matters (mean difference %.4f)", diff / (float)BRK_SR);
    /* FX 0: the whole chain against the dry break, all dry */
    brk_fx_defaults(&p);
    fx_run(&p, BRK_SR);
    for (i = 0; i < BRK_SR; i++)
        ref[i] = bl[i];
    for (i = 0; i < BRK_FX_SLOTS; i++)
        p.slot[i].on = 1u;
    p.wet = 0.0f;
    fx_run(&p, BRK_SR);
    for (i = 0; i < BRK_SR; i++)
        if (fabsf(bl[i] - ref[i]) > 1e-4f)
            same = 0;
    CHECK(same, "FX 0: the chain on but all dry");
}

/* an IMA ADPCM encoder for the test only (tools/prep_breaks.py has the real one) */
static const int16_t STEP[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50,
    55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494,
    544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
    18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int8_t ADJ[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
static void enc(const int16_t *in, uint8_t *out, uint32_t n)
{
    int32_t pred = 0, idx = 0;
    uint32_t i;
    memset(out, 0, (n + 1u) / 2u);
    for (i = 0; i < n; i++) {
        int32_t d = in[i] - pred, step = STEP[idx], code = 0, diff = step >> 3;
        if (d < 0) { code = 8; d = -d; }
        if (d >= step) { code |= 4; d -= step; diff += step; }
        if (d >= step >> 1) { code |= 2; d -= step >> 1; diff += step >> 1; }
        if (d >= step >> 2) { code |= 1; diff += step >> 2; }
        pred += (code & 8) ? -diff : diff;
        pred = pred > 32767 ? 32767 : pred < -32768 ? -32768 : pred;
        idx += ADJ[code & 7];
        idx = idx < 0 ? 0 : idx > 88 ? 88 : idx;
        out[i >> 1] |= (uint8_t)(code << ((i & 1u) * 4u));
    }
}

static void test_adpcm(void)
{
    static int16_t dec[40000];
    static uint8_t a[20000];
    adpcm_state_t st = {0, 0, 0};
    uint32_t n = brk_synth_len(RATE, BPM, 1), i;
    double sig = 0.0, err = 0.0, snr;
    fresh(1);
    if (n > 40000u)
        n = 40000u;
    enc(pcm, a, n);
    adpcm_decode(&st, a, dec, n);
    for (i = 0; i < n; i++) {
        sig += (double)pcm[i] * pcm[i];
        err += (double)(pcm[i] - dec[i]) * (pcm[i] - dec[i]);
    }
    snr = 10.0 * log10(sig / (err + 1.0));
    CHECK(snr > 20.0, "ADPCM round trip of the break: %.1f dB SNR", snr);
    CHECK(n / 2u < 22000u, "a bar at 22.05 kHz is %u bytes of ADPCM", n / 2u);
}

/* the pads' settings, tuned while held (brk_padset) */
static void test_pad_settings(void)
{
    brk_padset_t ps;
    brk_status_t st;
    uint32_t s = brk_step_len_samples(), i;
    float pk[4], peak;
    int32_t seen, sl[16];
    /* roll rate: 1/4 repeats far less often than 1/32 in the same time */
    uint32_t n4, n32;
    fresh(1);
    brk_padset_defaults(&ps);
    ps.roll_div[0] = 0u;                 /* R8 pad set to 1/4 */
    brk_padset(&ps);
    brk_play(1);
    render(buf, s * 2u + 10u, 0, 0, 0);
    brk_pad(PAD_ROLL8, 1);
    render(buf, s * 16u, 0, 0, 0);
    brk_status(&st);
    n4 = st.roll_n;
    brk_pad(PAD_ROLL8, 0);
    ps.roll_div[0] = 3u;                 /* now 1/32 */
    brk_padset(&ps);
    render(buf, s * 2u, 0, 0, 0);
    brk_pad(PAD_ROLL8, 1);
    render(buf, s * 16u, 0, 0, 0);
    brk_status(&st);
    n32 = st.roll_n;
    brk_pad(PAD_ROLL8, 0);
    CHECK(n4 >= 3u && n4 <= 4u && n32 >= 30u, "roll rate follows K1: 1/4 gave %u repeats, 1/32 gave %u", n4, n32);
    /* roll decay: each repeat quieter */
    fresh(1);
    brk_padset_defaults(&ps);
    ps.roll_div[1] = 1u;                 /* R16 pad at 1/8: one repeat every two steps */
    ps.roll_decay = 0.5f;
    brk_padset(&ps);
    brk_play(1);
    render(buf, s * 2u + 10u, 0, 0, 0);
    brk_pad(PAD_ROLL16, 1);
    render(buf, s, 0, 0, 0);             /* to the roll's first hit */
    for (i = 0; i < 4u; i++)
        pk[i] = render(buf, s * 2u, 0, 0, 0);
    brk_pad(PAD_ROLL16, 0);
    CHECK(pk[1] > pk[0] * 0.9f && pk[2] < pk[1] * 0.8f && pk[3] < pk[2] * 0.8f,
          "roll decay: the first repeat at the level, then quieter: %.3f %.3f %.3f %.3f", pk[0], pk[1], pk[2], pk[3]);
    /* roll level: ghost notes, a quarter as loud; and a swell (decay < 0) from there up */
    {
        float full = pk[1], g[4];
        fresh(1);
        brk_padset_defaults(&ps);
        ps.roll_div[1] = 1u;
        ps.roll_level = 25u;
        brk_padset(&ps);
        brk_play(1);
        render(buf, s * 2u + 10u, 0, 0, 0);
        brk_pad(PAD_ROLL16, 1);
        render(buf, s, 0, 0, 0);
        for (i = 0; i < 2u; i++)
            g[i] = render(buf, s * 2u, 0, 0, 0);
        brk_pad(PAD_ROLL16, 0);
        CHECK(g[1] > full * 0.18f && g[1] < full * 0.32f, "roll level 25%%: the repeats a quarter as loud (%.3f of %.3f)",
              g[1], full);
        fresh(1);
        ps.roll_decay = -0.5f;
        brk_padset(&ps);
        brk_play(1);
        render(buf, s * 2u + 10u, 0, 0, 0);
        brk_pad(PAD_ROLL16, 1);
        render(buf, s, 0, 0, 0);
        for (i = 0; i < 4u; i++)
            g[i] = render(buf, s * 2u, 0, 0, 0);
        brk_pad(PAD_ROLL16, 0);
        CHECK(g[1] < full * 0.32f && g[2] > g[1] * 1.3f && g[3] > g[2] * 1.1f,
              "roll swell: from the level up: %.3f %.3f %.3f", g[1], g[2], g[3]);
        brk_padset_defaults(&ps);
        brk_padset(&ps);
    }
    /* tape stop time: a quarter beat stops within two steps */
    fresh(1);
    brk_padset_defaults(&ps);
    ps.stop_beats = 0.25f;
    brk_padset(&ps);
    brk_play(1);
    render(buf, s * 2u, 0, 0, 0);
    brk_pad(PAD_TAPESTOP, 1);
    render(buf, s + 64u, 0, 0, 0);
    peak = render(buf, BLOCK, 0, 0, 0);
    brk_pad(PAD_TAPESTOP, 0);
    CHECK(peak < 0.01f, "tape stop at 1/4 beat: silent after a step (peak %.3f)", peak);
    /* gate length: 10% open is mostly silence */
    {
        uint32_t loud = 0u, n = s * 8u;
        fresh(1);
        brk_padset_defaults(&ps);
        ps.gate_len = 0.1f;
        brk_padset(&ps);
        brk_play(1);
        render(buf, s, 0, 0, 0);
        brk_pad(PAD_GATE, 1);
        render(buf, n, 0, 0, 0);
        for (i = 0; i < n; i++)
            if (fabsf(buf[i]) > 0.02f)
                loud++;
        brk_pad(PAD_GATE, 0);
        CHECK(loud < n / 4u, "gate 10%%: %u of %u samples sound", loud, n);
    }
    /* random amount 0: the loop as it is */
    {
        int ok = 1;
        fresh(1);
        brk_padset_defaults(&ps);
        ps.rnd_amount = 0.0f;
        brk_padset(&ps);
        brk_play(1);
        brk_pad(PAD_RANDOM, 1);
        render(buf, s * 8u, &seen, sl, 16);
        for (i = 0; i < (uint32_t)seen && i < 8u; i++)
            if (sl[i] != (int32_t)i)
                ok = 0;
        brk_pad(PAD_RANDOM, 0);
        CHECK(ok, "random at 0%% plays the loop");
    }
}

/* the dub delay: echoes ring on after the pad and the break stop */
static void test_dub(void)
{
    static int16_t line[32768];
    brk_fx_t p;
    uint32_t s = brk_step_len_samples(), n = s * 4u, i;
    float tail = 0.0f;
    fresh(1);
    brk_fx_init();
    brk_fx_defaults(&p);
    brk_fx_set(&p);
    brk_fx_delay_buffer(line, 32768u);
    brk_fx_tempo(BPM);
    brk_play(1);
    render(buf, n, 0, 0, 0);
    for (i = 0; i < n; i += BLOCK)
        brk_fx_process(buf + i, 0, 0, 0, 0, bl + i, br + i, n - i < BLOCK ? n - i : BLOCK, 1u << PAD_DUB);
    brk_play(0);
    brk_pad(PAD_DUB, 0);
    for (i = 0; i < BLOCK; i++)
        buf[i] = 0.0f;
    for (i = 0; i < s * 8u; i += BLOCK) {    /* silence in, two bars of it */
        uint32_t j;
        brk_fx_process(buf, 0, 0, 0, 0, bl, br, BLOCK, 0u);
        for (j = 0; j < BLOCK; j++)
            if (fabsf(bl[j]) > tail)
                tail = fabsf(bl[j]);
    }
    CHECK(tail > 0.01f, "dub echoes ring on after the pad (peak %.3f)", tail);
    brk_fx_delay_buffer(0, 0u);
}

/* the built-in styles: each one loads, has 16 slices and plays them in order straight */
static void test_styles(void)
{
    uint32_t k, bad = 0u;
    for (k = 0; k < brk_synth_count(); k++) {
        int32_t seen, sl[20], i, ok = 1;
        brk_init();
        brk_synth_style(pcm, RATE, k, &brk);
        brk_set_break(&brk);
        brk_tempo((float)brk.bpm_x100 / 100.0f);
        brk_play(1);
        render(buf, brk_step_len_samples() * 16u, &seen, sl, 20);
        for (i = 0; i < 16 && i < seen; i++)
            if (sl[i] != i)
                ok = 0;
        if (!ok || seen < 16 || brk.nslices != 16u || brk.len > 81920u)
            bad++;
    }
    CHECK(!bad && brk_synth_count() >= 5u, "%u styles, %u bad", brk_synth_count(), bad);
}

/* the soundboard: every sound sounds, stays inside -1..1 and ends; the siren holds until let go */

/* the pull-up: the break spins back, then starts again from step 0 */

/* the soundboard through the dub delay: echoes after the sound has stopped */

/* the white keys' own loops (brk_keyset): length, ping-pong, one shot, pitch, and the loop back after */
/* BREAK KAP FM-1, PRD A-85: a key in CLOUD mode plays grains of its window, held; let go, they fade */
/* BREAK KAP FM-1, PRD A-86: REC's pads as played (brk_padev): a pad held from the middle of a step to the middle of another */
/* BREAK KAP FM-1, PRD A-88: a STEP_KEY step plays its slice as its white key (here CLOUD), STEP_KEYHOLD steps hold it on */
static void test_keystep(void)
{
    static float buf[BLOCK];
    brk_keyset_t k;
    brk_step_t e;
    brk_status_t st;
    uint32_t i, b, seen[6] = {0, 0, 0, 0, 0, 0}, cl = 0u;
    float sl;
    fresh(1);
    brk_keyset_defaults(&k);
    k.mode = KEY_CLOUD;
    brk_keyset(3u, &k);
    for (i = 0; i < 16u; i++) {
        brk_step_get(i, &e);
        e.on = 1u;
        e.slice = (int8_t)(i % 4u == 0u ? 0 : BRK_NO_SLICE);
        e.flags = 0u;
        if (i == 4u || i == 5u || i == 6u) {
            e.slice = 3;
            e.flags = (uint8_t)(i == 4u ? STEP_KEY : STEP_KEY | STEP_KEYHOLD);
        }
        brk_step_set(i, &e);
    }
    brk_play(1);
    sl = 44100.0f * 60.0f / brk_get_tempo() / 4.0f;
    for (b = 0; b < (uint32_t)(sl * 9.0f) / BLOCK; b++) {
        render(buf, BLOCK, 0, 0, 0);
        brk_status(&st);
        if (st.step >= 3 && st.step <= 8 && st.key == 3)
            seen[st.step - 3]++;
        if (st.step >= 4 && st.step <= 6 && st.cloud)
            cl++;
    }
    CHECK(!seen[0] && seen[1] && seen[2] && seen[3] && !seen[4], "keystep: the key plays on steps 5-7 only (%u %u %u %u %u)", seen[0], seen[1], seen[2], seen[3], seen[4]);
    CHECK(cl > 0u, "keystep: as its key, a cloud");
    brk_play(0);
    brk_keyset_defaults(&k);
    brk_keyset(3u, &k);
}

static void test_padev(void)
{
    static float buf[BLOCK];
    brk_status_t st;
    uint32_t iv[1], b, first = 0xFFFFFFFFu, last = 0u, on = 0u;
    float sl;
    fresh(1);
    iv[0] = BRK_PEV(40u, 24u, PAD_FILTER);   /* step 2.5 to step 4 */
    brk_padev(iv, 1u, 16u);
    brk_play(1);
    sl = 44100.0f * 60.0f / brk_get_tempo() / 4.0f;   /* a step, in samples */
    for (b = 0; b < (uint32_t)(sl * 8.0f) / BLOCK; b++) {
        render(buf, BLOCK, 0, 0, 0);
        brk_status(&st);
        if (st.pads >> PAD_FILTER & 1u) {
            if (first == 0xFFFFFFFFu)
                first = b;
            last = b;
            on++;
        }
    }
    CHECK(first != 0xFFFFFFFFu, "padev: the pad played");
    CHECK(fabsf((float)first * BLOCK / sl - 2.5f) < 0.2f, "padev: it starts mid step 3 (%.2f steps in)", (float)first * BLOCK / sl);
    CHECK(fabsf((float)(last + 1u) * BLOCK / sl - 4.0f) < 0.2f, "padev: it ends at step 5 (%.2f)", (float)(last + 1u) * BLOCK / sl);
    brk_padev(iv, 0u, 16u);
    brk_play(0);
}

static void test_cloud(void)
{
    static float buf[RATE];
    brk_keyset_t k;
    brk_status_t st;
    grain_set_t g;
    float peak, p0;
    uint32_t i, n;
    fresh(1);
    brk_keyset_defaults(&k);
    k.mode = KEY_CLOUD;
    brk_keyset(3u, &k);
    brk_cloud_defaults(&g);
    brk_cloud(&g);
    brk_key(3, 1);
    render(buf, RATE / 10u, 0, 0, 0);
    peak = render(buf, RATE / 2u, 0, 0, 0);
    brk_status(&st);
    for (i = n = 0; i < GRAIN_N; i++)
        n += st.grain[i] != 0u;
    CHECK(peak > 0.05f && peak < 2.0f, "cloud: a held CLOUD key sounds (peak %.3f)", peak);
    CHECK(st.cloud && st.key == 3 && n >= 1u, "cloud: the status shows it and its grains (%u)", n);
    g.drift = 0u;                        /* DRIFT 0: the spot stays */
    brk_cloud(&g);
    render(buf, BLOCK, 0, 0, 0);
    brk_status(&st);
    p0 = st.pos;
    render(buf, RATE / 4u, 0, 0, 0);
    brk_status(&st);
    CHECK(st.pos == p0, "cloud: DRIFT 0 holds the spot (%.1f -> %.1f)", p0, st.pos);
    g.texture = 100u;                    /* thick and rough: still in bounds */
    g.size = 100u;
    g.scatter = 100u;
    brk_cloud(&g);
    peak = render(buf, RATE / 2u, 0, 0, 0);
    CHECK(peak > 0.05f && peak < 2.5f, "cloud: thick and rough stays in bounds (peak %.3f)", peak);
    brk_key(3, 0);
    render(buf, RATE / 2u, 0, 0, 0);
    peak = render(buf, RATE / 10u, 0, 0, 0);
    brk_status(&st);
    CHECK(peak < 0.001f && !st.cloud, "cloud: let go, it fades to silence (peak %.4f)", peak);
    /* playing: the cloud owns the sound while held; let go, the loop again */
    fresh(1);
    brk_keyset(3u, &k);
    brk_play(1);
    render(buf, RATE / 4u, 0, 0, 0);
    brk_key(3, 1);
    render(buf, RATE / 2u, 0, 0, 0);
    brk_status(&st);
    CHECK(st.cloud, "cloud: held while playing, the cloud plays");
    brk_key(3, 0);
    render(buf, RATE / 4u, 0, 0, 0);
    peak = render(buf, RATE / 4u, 0, 0, 0);
    brk_status(&st);
    CHECK(!st.cloud && peak > 0.05f, "cloud: let go while playing, the loop goes on (peak %.3f)", peak);
    brk_play(0);
}

static void test_key_loops(void)
{
    brk_keyset_t k;
    brk_status_t st;
    uint32_t sl = brk_step_len_samples(), i;
    float peak, p0;
    int rev_seen[2] = {0, 0};
    /* 4 slices (= 4 16ths of a 1-bar break), stopped: it restarts every 4 steps on the tempo */
    fresh(1);
    brk_keyset_defaults(&k);
    k.len = 5u;
    brk_keyset(2u, &k);
    brk_key(2, 1);
    render(buf, sl * 9u / 2u, 0, 0, 0);
    brk_status(&st);
    CHECK(st.key == 2 && st.key_n == 1u, "a held key loops (key %d, %u repeats after 4.5 steps)", st.key, st.key_n);
    CHECK(st.key_phase > 0.05f && st.key_phase < 0.25f, "and is an eighth into its second repeat (%.2f)", st.key_phase);
    CHECK(st.slice == 2 && st.pos >= (float)brk.slice[2] && st.pos < (float)brk.slice[6], "inside its 4-slice window");
    brk_key(2, 0);
    render(buf, sl * 5u, 0, 0, 0);
    brk_status(&st);
    CHECK(st.key == -1 && render(buf, BLOCK, 0, 0, 0) == 0.0f, "let go (stopped): it ends with its window");
    /* the jungle chops on a 2-bar break of 16 slices (an 8th each, as the bank's): 1.5 slices restart every 3 16ths
     * (3/16), 3 every 6 (3/8) */
    {
        static const uint8_t LEN[2] = {8u, 9u};
        static const uint32_t N[2] = {2u, 1u};
        static const float PH[2] = {1.0f / 3.0f, 1.0f / 6.0f};
        for (i = 0; i < 2u; i++) {
            fresh(1);
            brk.bars = 2u;               /* (the synth's bar of 16 slices played as 2 bars: a slice an 8th) */
            brk_set_break(&brk);
            brk_keyset_defaults(&k);
            k.len = LEN[i];
            brk_keyset(3u, &k);
            brk_key(3, 1);
            render(buf, sl * 7u, 0, 0, 0);
            brk_status(&st);
            CHECK(st.key == 3 && st.key_n == N[i] && fabsf(st.key_phase - PH[i]) < 0.06f,
                  "length %s: %u repeats in 7 16ths, %.2f into the next", i ? "3/8" : "3/16", st.key_n, st.key_phase);
            brk_key(3, 0);
        }
    }
    /* ping-pong: every other repeat backwards */
    fresh(1);
    brk_keyset_defaults(&k);
    k.mode = KEY_PINGPONG;
    brk_keyset(5u, &k);
    brk_key(5, 1);
    for (i = 0; i < 6u; i++) {
        render(buf, sl / 2u, 0, 0, 0);
        brk_status(&st);
        rev_seen[st.key_rev ? 1 : 0] |= 1 << (st.key_n & 1u);
        render(buf, sl / 2u, 0, 0, 0);
    }
    CHECK(rev_seen[0] == 1 && rev_seen[1] == 2, "ping-pong: even repeats forwards, odd ones backwards (%d %d)",
          rev_seen[0], rev_seen[1]);
    brk_key(5, 0);
    /* one shot: once through, then quiet while still held */
    fresh(1);
    brk_keyset_defaults(&k);
    k.mode = KEY_ONESHOT;
    brk_keyset(4u, &k);
    brk_key(4, 1);
    peak = render(buf, sl, 0, 0, 0);
    render(buf, sl / 4u, 0, 0, 0);
    CHECK(peak > 0.05f && render(buf, sl * 2u, 0, 0, 0) < 0.001f, "one shot: plays (%.2f), then quiet while held", peak);
    k.mode = KEY_LOOP;                   /* turned back to a loop while held: it loops again */
    brk_keyset(4u, &k);
    render(buf, sl, 0, 0, 0);
    CHECK(render(buf, sl, 0, 0, 0) > 0.05f, "a one shot turned back to a loop while held loops again");
    brk_key(4, 0);
    /* pitch: +12 runs through the break twice as fast */
    fresh(1);
    brk_key(0, 1);
    render(buf, BLOCK, 0, 0, 0);
    brk_status(&st);
    p0 = st.pos;
    render(buf, BLOCK * 4u, 0, 0, 0);
    brk_status(&st);
    p0 = st.pos - p0;
    brk_key(0, 0);
    fresh(1);
    brk_keyset_defaults(&k);
    k.pitch = 12;
    brk_keyset(0u, &k);
    brk_key(0, 1);
    render(buf, BLOCK, 0, 0, 0);
    brk_status(&st);
    peak = st.pos;
    render(buf, BLOCK * 4u, 0, 0, 0);
    brk_status(&st);
    CHECK(fabsf((st.pos - peak) / p0 - 2.0f) < 0.05f, "a key's +12 plays at twice the speed (%.2f)", (st.pos - peak) / p0);
    brk_key(0, 0);
    /* playing: a whole-bar loop from slice 8 owns the voice; let go, the loop takes over at the next slice */
    {
        int32_t seen, sls[40], ok = 1;
        fresh(1);
        brk_keyset_defaults(&k);
        k.len = 7u;                      /* 16 slices: the whole bar */
        brk_keyset(8u, &k);
        brk_play(1);
        render(buf, sl / 2u, 0, 0, 0);
        brk_key(8, 1);
        render(buf, sl * 20u, &seen, sls, 40);
        brk_status(&st);
        for (i = 1; i < (uint32_t)seen; i++)
            if (sls[i] != 8)
                ok = 0;
        CHECK(ok && st.key == 8 && st.key_n == 1u, "playing, a 1-bar key loop holds for 20 steps (repeats %u)", st.key_n);
        brk_key(8, 0);
        render(buf, sl * 2u, &seen, sls, 40);
        brk_status(&st);
        CHECK(st.key == -1 && st.slice != 8, "let go, the loop plays on (slice %d)", st.slice);
    }
}

/* MIDI clock: 24 straight ticks a beat out (swing or not); in, the loop eases onto an outside clock's 16ths */
static void test_clock(void)
{
    uint16_t off[64];
    uint32_t sl = brk_step_len_samples(), t, n, total, k, last = 0, bad = 0;
    int pass;
    for (pass = 0; pass < 2; pass++) {
        fresh(1);
        brk_swing(pass ? 0.66f : 0.5f);
        brk_play(1);
        total = 0;
        for (t = 0; t < sl * 16u; t += 64u) {   /* one bar */
            brk_render(buf, 64);
            n = brk_clock_ticks(off, 64);
            for (k = 0; k < n; k++) {
                uint32_t at = t + off[k];
                if (at >= sl * 16u)
                    break;               /* (the next bar's first) */
                if (total && (at - last > sl / 6u + 2u || at - last < sl / 6u - 2u))
                    bad++;
                last = at;
                total++;
            }
        }
        CHECK(total == 96u && !bad, "clock out: %u ticks a bar (96), %u uneven%s", total, bad, pass ? ", with swing" : "");
    }
    /* in: the clock's 16ths begin 0.4 of a step after the loop's; synced every beat, the loop moves onto them */
    {
        uint32_t ext0 = sl * 2u / 5u, beat = sl * 4u, nb = 0;
        int32_t last_step = -9, d = 99999;
        brk_status_t st;
        fresh(1);
        brk_play(1);
        for (t = 0; t < beat * 12u; t += 16u) {
            if (t >= ext0 && (t - ext0) / beat >= nb) {   /* a beat of the outside clock began in the last block */
                uint32_t at = ext0 + nb * beat;
                brk_sync(nb * 4u, (float)(t - at));
                nb++;
            }
            brk_render(buf, 16);
            brk_status(&st);
            if (st.step != last_step) {
                last_step = st.step;
                if (t > beat * 10u) {    /* the loop's step boundary against the clock's nearest */
                    int32_t rel = (int32_t)((t + 16u - ext0) % sl);
                    if (rel > (int32_t)sl / 2)
                        rel -= (int32_t)sl;
                    if (rel < 0 ? -rel < (d < 0 ? -d : d) : rel < (d < 0 ? -d : d))
                        d = rel;
                }
            }
        }
        CHECK(d > -48 && d < 48, "clock in: the loop's steps land on the clock's (%d samples off, was %u)", d, ext0);
    }
    /* a SYNC OFFSET (BREAK KAP FM-1): the loop 95 ms ahead of the clock, or 40 behind it, from the first beats on */
    {
        uint32_t pass;
        for (pass = 0; pass < 2u; pass++) {
            float ofs = pass ? 40.0f * BRK_SR / 1000.0f : -95.0f * BRK_SR / 1000.0f;
            uint32_t beat = sl * 4u, nb = 0, waits = 0;
            int32_t worst = 0, last_step = -9;
            brk_status_t st;
            fresh(1);
            brk_play(1);
            for (t = 0; t < beat * 9u; t += 16u) {
                if (t / beat >= nb) {
                    if (brk_sync_to(nb * 4u, (float)(t - nb * beat) - ofs, nb < 3u))
                        nb++;
                    else
                        waits++;
                }
                brk_render(buf, 16);
                brk_status(&st);
                if (st.step != last_step) {
                    last_step = st.step;
                    if (t > beat * 2u) {   /* this step against the clock's own, ofs from it */
                        int32_t want = (int32_t)((float)(t + 8u) - ofs), rel = want % (int32_t)sl;
                        if (rel > (int32_t)sl / 2)
                            rel -= (int32_t)sl;
                        if (((want - rel) / (int32_t)sl) % 16 != st.step)
                            rel = 99999;
                        if ((rel < 0 ? -rel : rel) > (worst < 0 ? -worst : worst))
                            worst = rel;
                    }
                }
            }
            CHECK(waits && worst > -48 && worst < 48, "clock in, %s: each step where it should be (%d samples off)",
                  pass ? "40 ms behind" : "95 ms ahead", worst);
        }
    }
    /* far off: it jumps to where the clock is */
    {
        brk_status_t st;
        fresh(1);
        brk_play(1);
        render(buf, sl * 3u + sl / 2u, 0, 0, 0);
        brk_sync(40u, 0.0f);
        render(buf, sl / 2u, 0, 0, 0);
        brk_status(&st);
        CHECK(st.step == 41 % 16, "clock in, far off: the loop jumps to the clock's 16th (step %d, want %d)", st.step, 41 % 16);
    }
}

/* pitch, KEEP LENGTH: a 1 kHz tone pitched +12 plays at 2 kHz, but the voice runs at its own speed */
static void test_keep_length(void)
{
    static brk_break_t tone;
    uint32_t i, n = 22050u, zc[2], mode;
    float adv[2];
    for (i = 0; i < n; i++)
        pcm[i] = (int16_t)(12000.0f * sinf(6.2831853f * (float)i * (1000.0f / 22050.0f)));
    for (mode = 0; mode < 2u; mode++) {
        brk_status_t st;
        float p0;
        uint32_t k;
        brk_init();
        tone.pcm = pcm;
        tone.len = n;
        tone.rate = 22050u;
        tone.bpm_x100 = 12000u;
        tone.bars = 1u;
        tone.nslices = 1u;
        tone.slice[0] = 0u;
        tone.slice[1] = n;
        brk_set_break(&tone);
        brk_tempo(120.0f);
        brk_pitch(12.0f);
        brk_pitch_mode((int)mode, 30.0f);
        brk_key(0, 1);
        render(buf, 4096u, 0, 0, 0);
        brk_status(&st);
        p0 = st.pos;
        render(buf, 8192u, 0, 0, 0);
        brk_status(&st);
        adv[mode] = (st.pos - p0) / (8192.0f * 0.5f);   /* 1: the voice at its own speed (22.05 kHz into 44.1) */
        for (k = 1, zc[mode] = 0; k < 8192u; k++)
            if ((buf[k - 1] < 0.0f) != (buf[k] < 0.0f))
                zc[mode]++;
        brk_key(0, 0);
    }
    brk_pitch(0.0f);
    brk_pitch_mode(0, 30.0f);
    CHECK(adv[0] > 1.9f && adv[0] < 2.1f && zc[0] > 700u && zc[0] < 790u,
          "pitch SPEED: +12 runs twice as fast (%.2f) at 2 kHz (%u crossings)", adv[0], zc[0]);
    CHECK(adv[1] > 0.95f && adv[1] < 1.05f && zc[1] > 690u && zc[1] < 800u,
          "pitch KEEP LENGTH: +12 runs at its own speed (%.2f) but sounds at 2 kHz (%u crossings)", adv[1], zc[1]);
}

/* the gate: at 25 % each slice of the loop sounds for a quarter of its length, then it is quiet until the next */
static void test_gate(void)
{
    uint32_t sl, i;
    float early[2], late[2];
    int g;
    for (g = 0; g < 2; g++) {
        fresh(1);                        /* 1 bar, 16 slices: a slice a step */
        sl = brk_step_len_samples();     /* (at fresh's tempo) */
        brk_gate(g ? 0.25f : 1.0f);
        brk_play(1);
        render(buf, sl * 4u, 0, 0, 0);   /* into step 4 */
        early[g] = late[g] = 0.0f;
        for (i = 0; i < 4u; i++) {       /* in each of the next steps: its first fifth, and its second half */
            render(buf, sl, 0, 0, 0);
            {
                uint32_t k;
                for (k = 0; k < sl / 5u; k++)
                    if (fabsf(buf[k]) > early[g])
                        early[g] = fabsf(buf[k]);
                for (k = sl / 2u; k < sl; k++)
                    if (fabsf(buf[k]) > late[g])
                        late[g] = fabsf(buf[k]);
            }
        }
    }
    brk_gate(1.0f);
    CHECK(early[1] > early[0] * 0.8f && late[1] < 0.002f && late[0] > 0.01f,
          "gate 25%%: each slice's start sounds (%.3f), its second half is quiet (%.4f; ungated %.3f)",
          early[1], late[1], late[0]);
}

/* a break change (ALGORITHM): muted, the break runs on silent; the next one swapped in waits for the next step,
 * then sounds; stopped, it is in at once */
static void test_swap(void)
{
    static int16_t pcm2[200000];
    static brk_break_t b2;
    uint32_t sl;
    float pk;
    fresh(1);
    brk_synth_break(pcm2, RATE, BPM, 1u, &b2);
    sl = brk_step_len_samples();
    brk_play(1);
    render(buf, sl * 3u + sl / 4u, 0, 0, 0);     /* a quarter into step 3 */
    brk_mute(1);
    render(buf, 512u, 0, 0, 0);                   /* (the fade: two renders) */
    pk = render(buf, sl / 4u, 0, 0, 0);
    CHECK(pk < 1e-4f, "muted: silent (%.5f)", pk);
    brk_swap_break(&b2);
    render(buf, sl / 8u, 0, 0, 0);
    CHECK(brk_get_break() == &brk, "the new break waits for the next step");
    pk = render(buf, sl, 0, 0, 0);                /* past step 4's start */
    CHECK(brk_get_break() == &b2 && pk > 0.01f, "in on the next step, and sounding (%.3f)", pk);
    brk_play(0);
    render(buf, 1024u, 0, 0, 0);
    brk_swap_break(&brk);
    render(buf, 256u, 0, 0, 0);
    CHECK(brk_get_break() == &brk, "stopped: in at once");
}

/* the snap: where a key pressed while playing begins. A 1-bar break of 16 slices: a slice is a 16th */
static void test_snap(void)
{
    uint32_t sl, t;
    int32_t at;
    brk_status_t st;
    /* 2 slices: pressed in step 0, it waits for step 2 (not 1) */
    fresh(1);
    sl = brk_step_len_samples();
    brk_snap(2.0f);
    brk_play(1);
    render(buf, sl / 2u, 0, 0, 0);
    brk_key(9, 1);
    brk_key(9, 0);
    render(buf, sl, 0, 0, 0);            /* well into step 1 */
    brk_status(&st);
    CHECK(st.step == 1 && st.slice == 1, "snap 2 slices: not yet at step 1 (slice %d)", st.slice);
    render(buf, sl, 0, 0, 0);            /* into step 2 */
    brk_status(&st);
    CHECK(st.step == 2 && st.slice == 9, "snap 2 slices: the key begins at step 2 (slice %d)", st.slice);
    /* OFF: at once, mid-step; and a quarter slice: a quarter step on */
    {
        float q[2] = {0.0f, 0.25f};
        int k;
        for (k = 0; k < 2; k++) {
            fresh(1);
            sl = brk_step_len_samples();
            brk_snap(q[k]);
            brk_play(1);
            render(buf, sl + sl / 10u, 0, 0, 0);   /* a tenth into step 1 */
            brk_key(12, 1);
            for (t = 0, at = -1; t < sl; t += 16u) {
                brk_render(buf, 16);
                brk_status(&st);
                if (st.slice == 12) {
                    at = (int32_t)t;
                    break;
                }
            }
            brk_key(12, 0);
            if (k == 0)
                CHECK(at >= 0 && at < 64, "snap OFF: the key at once (%d samples)", at);
            else
                CHECK(at > (int32_t)(sl * 3u / 20u) - 64 && at < (int32_t)(sl * 3u / 20u) + 64,
                      "snap 1/4 slice: the key a quarter step in (%d samples, want %u)", at, sl * 3u / 20u);
        }
    }
    brk_snap(1.0f);
}

/* the reverb: an impulse rings on, decays, comes out different left and right; a bigger size rings longer; a second
 * REVERB slot passes the sound on */
static float rv_energy(float size, uint32_t from, uint32_t to, int two, float *corr)
{
    brk_fx_t p;
    uint32_t i, n = BRK_SR * 4u;
    float e = 0.0f, lr = 0.0f, ll = 0.0f, rr = 0.0f;
    for (i = 0; i < n; i++)
        buf[i] = i == 100u ? 1.0f : 0.0f;
    brk_fx_defaults(&p);
    brk_fx_slot_defaults(&p.slot[0], FXT_REVERB);
    p.slot[0].on = 1u;
    p.slot[0].mix = 1.0f;
    p.slot[0].p[0] = size;
    p.slot[0].p[2] = 0.0f;
    if (two) {
        p.slot[2] = p.slot[0];
    }
    fx_run(&p, n);
    for (i = from; i < to; i++) {
        e += bl[i] * bl[i] + br[i] * br[i];
        lr += bl[i] * br[i];
        ll += bl[i] * bl[i];
        rr += br[i] * br[i];
    }
    if (corr)
        *corr = lr / sqrtf(ll * rr + 1e-12f);
    return e;
}

static void test_reverb(void)
{
    float early, late, big_late, corr, one, two;
    early = rv_energy(0.6f, BRK_SR / 10u, BRK_SR / 2u, 0, &corr);
    late = rv_energy(0.6f, BRK_SR * 2u, BRK_SR * 3u, 0, 0);
    big_late = rv_energy(1.0f, BRK_SR * 2u, BRK_SR * 3u, 0, 0);
    CHECK(early > 1e-3f && late < early * 0.05f, "reverb: an impulse rings (%.4f) and dies away (%.6f 2 s on)", early, late);
    CHECK(corr < 0.5f && corr > -0.5f, "reverb: left and right differ (correlation %.2f)", corr);
    CHECK(big_late > late * 4.0f, "reverb: a bigger size rings longer (%.6f against %.6f 2 s on)", big_late, late);
    one = rv_energy(0.6f, 0u, BRK_SR, 0, 0);
    two = rv_energy(0.6f, 0u, BRK_SR, 1, 0);
    CHECK(fabsf(two - one) < one * 0.01f, "reverb: a second REVERB slot passes the sound on (%.4f, %.4f)", one, two);
    {   /* a listen: the break through the plate */
        brk_fx_t p;
        uint32_t n = BRK_SR * 4u;
        fresh(1);
        brk_play(1);
        render(buf, n, 0, 0, 0);
        brk_fx_defaults(&p);
        brk_fx_slot_defaults(&p.slot[0], FXT_REVERB);
        p.slot[0].on = 1u;
        p.slot[0].mix = 0.5f;
        fx_run(&p, n);
        wav("reverb.wav", bl, br, n);
    }
}

/* STOP: the break fades out at once (a key held loops on) */
static void test_stop(void)
{
    fresh(1);
    brk_play(1);
    render(buf, brk_step_len_samples() * 4u + 100u, 0, 0, 0);
    brk_play(0);
    render(buf, 441u, 0, 0, 0);          /* 10 ms */
    CHECK(render(buf, BLOCK * 4u, 0, 0, 0) == 0.0f, "stop: the break is quiet 10 ms on");
    fresh(1);
    brk_play(1);
    render(buf, brk_step_len_samples() * 2u, 0, 0, 0);
    brk_play(0);
    render(buf, BLOCK, 0, 0, 0);
    brk_key(5, 1);                       /* stopped, a key still plays and loops */
    render(buf, brk_step_len_samples() * 3u, 0, 0, 0);
    CHECK(render(buf, brk_step_len_samples(), 0, 0, 0) > 0.05f, "stop: a key pressed after still loops");
    brk_key(5, 0);
}

/* the DELAY slot: a click comes back on the left at the time, then on the right, ping-pong; and the slices' own
 * effects: a level of 0 silences that slice alone, a LO-PASS darkens it, an ECHO throws it alone into the delay */
static int16_t dly_line[32768];
static void test_delay_slices(void)
{
    brk_fx_t p;
    uint32_t i, n = BRK_SR * 2u, T = (uint32_t)(3.0f * 22050.0f * 60.0f / (170.0f * 4.0f)) * 2u, pkl = 0, pkr = 0;
    float ml = 0.0f, mr = 0.0f;
    brk_fx_init();
    brk_fx_delay_buffer(dly_line, 32768u);
    brk_fx_tempo(170.0f);
    for (i = 0; i < n; i++)
        buf[i] = i == 1000u ? 1.0f : 0.0f;
    brk_fx_defaults(&p);
    brk_fx_slot_defaults(&p.slot[0], FXT_DELAY);   /* 3/16 */
    p.slot[0].on = 1u;
    p.slot[0].mix = 1.0f;
    brk_fx_set(&p);
    for (i = 0; i < n; i += BLOCK)
        brk_fx_process(buf + i, 0, 0, 0, 0, bl + i, br + i, BLOCK, 0u);
    for (i = 1100u; i < 1000u + T + T / 2u; i++) {   /* the first echo: left only */
        if (fabsf(bl[i]) > ml) { ml = fabsf(bl[i]); pkl = i; }
        if (fabsf(br[i]) > mr) mr = fabsf(br[i]);
    }
    CHECK(ml > 0.02f && mr < ml * 0.1f && pkl > 1000u + T - 8u && pkl < 1000u + T + 8u,
          "delay: the first echo on the left at 3/16 (%u samples on, want %u; right %.3f)", pkl - 1000u, T, mr);
    ml = mr = 0.0f;
    for (i = 1000u + T + T / 2u; i < 1000u + 2u * T + T / 2u; i++) {   /* the second: right */
        if (fabsf(br[i]) > mr) { mr = fabsf(br[i]); pkr = i; }
        if (fabsf(bl[i]) > ml) ml = fabsf(bl[i]);
    }
    CHECK(mr > 0.02f && ml < mr * 0.1f && pkr > 1000u + 2u * T - 12u && pkr < 1000u + 2u * T + 12u,
          "delay: the second on the right, ping-pong (%u on)", pkr - 1000u);
    brk_fx_delay_buffer(0, 0u);
    /* the slices' own effects, through the engine */
    {
        brk_slicefx_t f;
        uint32_t sl, k, zc[2];
        float lv[2], e_on, e_off;
        static float ebuf[BRK_SR * 2u];
        for (k = 0; k < 2u; k++) {       /* level: slice 4 at 0 */
            fresh(1);
            sl = brk_step_len_samples();
            brk_slicefx_defaults(&f);
            f.level = k ? 0u : 100u;
            brk_slicefx(4u, &f);
            brk_play(1);
            render(buf, sl * 4u + sl / 10u, 0, 0, 0);
            lv[k] = render(buf, sl * 8u / 10u, 0, 0, 0);    /* inside step 4 */
        }
        CHECK(lv[0] > 0.05f && lv[1] < 0.001f, "slice level 0: that slice silent (%.3f, was %.3f)", lv[1], lv[0]);
        for (k = 0; k < 2u; k++) {       /* LO-PASS on slice 2 (a snare's hiss): fewer zero crossings */
            uint32_t j;
            fresh(1);
            sl = brk_step_len_samples();
            brk_slicefx_defaults(&f);
            f.type = k ? SLX_LOPASS : SLX_OFF;
            f.amount = 85u;
            brk_slicefx(2u, &f);
            brk_play(1);
            render(buf, sl * 2u + 64u, 0, 0, 0);
            render(buf, sl / 2u, 0, 0, 0);
            for (j = 1, zc[k] = 0; j < sl / 2u; j++)
                if ((buf[j - 1] < 0.0f) != (buf[j] < 0.0f))
                    zc[k]++;
        }
        CHECK(zc[1] < zc[0] / 2u, "slice LO-PASS: darker (%u crossings, was %u)", zc[1], zc[0]);
        /* ECHO on slice 0 only: its throw is there while slice 0 plays, and nothing while slice 1 does */
        fresh(1);
        sl = brk_step_len_samples();
        brk_slicefx_defaults(&f);
        f.type = SLX_ECHO;
        f.amount = 100u;
        brk_slicefx(0u, &f);
        brk_sends(ebuf, 0);
        brk_play(1);
        render(buf, sl / 2u, 0, 0, 0);
        for (i = 0, e_on = 0.0f; i < sl / 2u; i++)
            e_on += fabsf(ebuf[i]);
        render(buf, sl / 2u + 64u, 0, 0, 0);
        render(buf, sl / 2u, 0, 0, 0);
        for (i = 0, e_off = 0.0f; i < sl / 2u; i++)
            e_off += fabsf(ebuf[i]);
        brk_sends(0, 0);
        CHECK(e_on > 1.0f && e_off < 0.01f, "slice ECHO: slice 0 thrown (%.2f), slice 1 not (%.4f)", e_on, e_off);
    }
}

/* EQ: flat at 0.5; LOW +12 dB lifts 60 Hz four times, HIGH -12 dB drops 12 kHz to a quarter. TAPE: drive puts
 * harmonics on a pure tone; wow makes its pitch wander */
static float tone_peak_a(float hz, float amp, int type, float p0, float p1, float p2, float mix, uint32_t from)
{
    brk_fx_t p;
    uint32_t i, n = BRK_SR;
    float pk = 0.0f;
    for (i = 0; i < n; i++)
        buf[i] = amp * sinf(6.2831853f * hz * (float)i / (float)BRK_SR);
    brk_fx_defaults(&p);
    brk_fx_slot_defaults(&p.slot[0], type);
    p.slot[0].on = 1u;
    p.slot[0].p[0] = p0;
    p.slot[0].p[1] = p1;
    p.slot[0].p[2] = p2;
    p.slot[0].mix = mix;
    fx_run(&p, n);
    for (i = from; i < n; i++)
        if (fabsf(bl[i]) > pk)
            pk = fabsf(bl[i]);
    return pk;
}

static float tone_peak(float hz, int type, float p0, float p1, float p2, float mix, uint32_t from)
{
    return tone_peak_a(hz, 0.25f, type, p0, p1, p2, mix, from);
}

static void test_eq_tape(void)
{
    float flat = tone_peak(1000.0f, FXT_EQ, 0.5f, 0.5f, 0.5f, 0.5f, 4000u);
    float low = tone_peak(60.0f, FXT_EQ, 1.0f, 0.5f, 0.5f, 0.5f, 8000u);
    float high = tone_peak(12000.0f, FXT_EQ, 0.5f, 0.5f, 0.0f, 0.5f, 4000u);
    float mid = tone_peak(1000.0f, FXT_EQ, 0.5f, 1.0f, 0.5f, 0.5f, 4000u);
    CHECK(fabsf(flat - 0.25f) < 0.01f, "EQ flat: a 1 kHz tone through unchanged (%.3f of 0.25)", flat);
    CHECK(low > 0.85f && low < 1.15f, "EQ LOW +12 dB: 60 Hz four times (%.3f from 0.25)", low);
    CHECK(high > 0.05f && high < 0.08f, "EQ HIGH -12 dB: 12 kHz to a quarter (%.3f from 0.25)", high);
    CHECK(mid > 0.85f && mid < 1.15f, "EQ MID +12 dB at 1 kHz: four times (%.3f)", mid);
    {   /* TAPE: the drive's harmonics (what is left after a notch at the tone), and the wow's wandering */
        uint32_t i, last = 0, nz = 0;
        float lo = 1e9f, hi = 0.0f, res = 0.0f, x1 = 0.0f, x2 = 0.0f;
        float w0 = 6.2831853f * 1000.0f / (float)BRK_SR, cw = 2.0f * cosf(w0);
        tone_peak(1000.0f, FXT_TAPE, 1.0f, 0.0f, 0.0f, 1.0f, 0u);
        for (i = 4000u; i < BRK_SR; i++) {   /* a notch at 1 kHz: x[n] - 2cos(w) x[n-1] + x[n-2] */
            float y = bl[i] - cw * x1 + x2;
            x2 = x1;
            x1 = bl[i];
            if (i > 4010u && fabsf(y) > res)
                res = fabsf(y);
        }
        CHECK(res > 0.02f, "TAPE drive: harmonics on a pure tone (%.3f left past a notch at it)", res);
        tone_peak(1000.0f, FXT_TAPE, 0.0f, 0.0f, 1.0f, 1.0f, 0u);
        for (i = 4001u; i < BRK_SR; i++)  /* the periods between upward zero crossings */
            if (bl[i - 1] < 0.0f && bl[i] >= 0.0f) {
                float at = (float)(i - 1u) + bl[i - 1] / (bl[i - 1] - bl[i]);
                if (nz++) {
                    float per = at - (float)last * 0.001f;
                    if (per < lo) lo = per;
                    if (per > hi) hi = per;
                }
                last = (uint32_t)(at * 1000.0f);
            }
        CHECK(hi - lo > 0.15f, "TAPE wow: the pitch wanders (periods %.2f .. %.2f samples)", lo, hi);
    }
}

/* the DJ filter is the break's: a low-passed break goes dark while the kick joining through the chain and the
 * drums around it stay bright */
static void test_dj_break(void)
{
    static float tone[BLOCK], z[BLOCK];
    brk_fx_t p;
    uint32_t i, b;
    float pk[3];
    int which;
    for (i = 0; i < BLOCK; i++) {
        tone[i] = 0.25f * sinf(6.2831853f * 4000.0f * (float)i / (float)BRK_SR);
        z[i] = 0.0f;
    }
    for (which = 0; which < 3; which++) {   /* the tone as the break, as thru (drums through the chain), as post
                                             * (drums around it) */
        brk_fx_init();
        brk_fx_defaults(&p);
        p.dj = -1.0f;
        brk_fx_set(&p);
        pk[which] = 0.0f;
        for (b = 0; b < 60u; b++) {
            brk_fx_process(which == 0 ? tone : z, which == 1 ? tone : 0, 0, 0, which == 2 ? tone : 0, bl, br, BLOCK, 0u);
            if (b > 40u)
                for (i = 0; i < BLOCK; i++)
                    if (fabsf(bl[i]) > pk[which])
                        pk[which] = fabsf(bl[i]);
        }
    }
    CHECK(pk[0] < 0.01f && pk[1] > 0.2f && pk[2] > 0.2f,
          "DJ filter low-passed: the break %.3f, drums through the chain %.3f, drums around it %.3f", pk[0], pk[1],
          pk[2]);
}

/* MULTIBAND: the bands sum back to the input untouched; a band pressed holds its level, the others don't move; CLIP:
 * clean below its edge, held at its ceiling above */
static void test_mb_clip(void)
{
    float gr[3], lv[3];
    float f60 = tone_peak(60.0f, FXT_MBCOMP, 0.0f, 0.0f, 0.0f, 1.0f, 8000u);
    float f1k = tone_peak(1000.0f, FXT_MBCOMP, 0.0f, 0.0f, 0.0f, 1.0f, 4000u);
    float f8k = tone_peak(8000.0f, FXT_MBCOMP, 0.0f, 0.0f, 0.0f, 1.0f, 4000u);
    float lo_q, lo_l, k1;
    CHECK(fabsf(f60 - 0.25f) < 0.01f && fabsf(f1k - 0.25f) < 0.01f && fabsf(f8k - 0.25f) < 0.01f,
          "MULTIBAND at 0: the bands sum back (60 Hz %.3f, 1 kHz %.3f, 8 kHz %.3f of 0.25)", f60, f1k, f8k);
    lo_q = tone_peak_a(60.0f, 0.05f, FXT_MBCOMP, 1.0f, 0.0f, 0.0f, 1.0f, 30000u);
    lo_l = tone_peak_a(60.0f, 0.25f, FXT_MBCOMP, 1.0f, 0.0f, 0.0f, 1.0f, 30000u);
    brk_fx_mb_meter(0u, gr, lv);
    CHECK(lo_l / lo_q < 1.5f && lo_l / lo_q > 1.0f, "MULTIBAND LOW: 14 dB more in, %.1f dB more out", 
          20.0f * log10f(lo_l / lo_q));
    CHECK(gr[0] < 0.4f && gr[1] > 0.95f && gr[2] > 0.95f, "MULTIBAND LOW: its reduction shown (%.2f %.2f %.2f)",
          gr[0], gr[1], gr[2]);
    k1 = tone_peak(1000.0f, FXT_MBCOMP, 1.0f, 0.0f, 0.0f, 1.0f, 4000u);
    CHECK(fabsf(k1 - 0.25f) < 0.025f, "MULTIBAND LOW pressed: 1 kHz untouched (%.3f)", k1);
    k1 = tone_peak(1000.0f, FXT_CLIP, 0.0f, 0.5f, 0.0f, 1.0f, 4000u);
    CHECK(fabsf(k1 - 0.25f) < 0.01f, "CLIP at 0 dB in: clean (%.3f)", k1);
    k1 = tone_peak(1000.0f, FXT_CLIP, 1.0f, 0.0f, 0.5f, 1.0f, 4000u);
    CHECK(k1 > 0.48f && k1 < 0.51f, "CLIP +24 dB into -6 dB: held at the ceiling (%.3f)", k1);
    k1 = tone_peak(1000.0f, FXT_CLIP, 1.0f, 1.0f, 0.5f, 1.0f, 4000u);
    CHECK(k1 > 0.48f && k1 < 0.51f, "CLIP hard: held at the ceiling too (%.3f)", k1);
}

/* slot 0 emptied for a block: its state (the levels followed) from nothing for the next run */
static void mb_fresh(void)
{
    static float z[BLOCK], zl[BLOCK], zr[BLOCK];
    brk_fx_t e;
    brk_fx_defaults(&e);
    brk_fx_slot_defaults(&e.slot[0], FXT_EMPTY);
    brk_fx_init();
    brk_fx_set(&e);
    brk_fx_process(z, 0, 0, 0, 0, zl, zr, BLOCK, 0u);
}

/* MB COMP's detail (PRD A-49a): a tone through slot 0's MB COMP with the band amounts a[] and the detail m; the peak
 * from `from` on (from < to), its meter afterwards */
static float mb_peak(float hz, float amp, const float *a, const brk_mbc_t *m, uint32_t from, uint32_t to,
                     float *gr, float *lvl)
{
    brk_fx_t p;
    uint32_t i, n = BRK_SR;
    float pk = 0.0f;
    for (i = 0; i < n; i++)
        buf[i] = amp * sinf(6.2831853f * hz * (float)i / (float)BRK_SR);
    brk_fx_defaults(&p);
    brk_fx_slot_defaults(&p.slot[0], FXT_MBCOMP);
    p.slot[0].on = 1u;
    p.slot[0].p[0] = a[0];
    p.slot[0].p[1] = a[1];
    p.slot[0].p[2] = a[2];
    p.slot[0].mix = 1.0f;
    mb_fresh();
    brk_fx_set(&p);
    brk_fx_set_mbc(0u, m);
    for (i = 0; i < n; i += BLOCK)
        brk_fx_process(buf + i, 0, 0, 0, 0, bl + i, br + i, n - i < BLOCK ? n - i : BLOCK, 0u);
    for (i = from; i < to && i < n; i++)
        if (fabsf(bl[i]) > pk)
            pk = fabsf(bl[i]);
    if (gr && lvl)
        brk_fx_mb_meter(0u, gr, lvl);
    return pk;
}

static void test_mb_detail(void)
{
    static const float none[3] = {0.0f, 0.0f, 0.0f}, low[3] = {1.0f, 0.0f, 0.0f}, all[3] = {1.0f, 1.0f, 1.0f};
    brk_mbc_t m, d;
    float gr[3], lvl[3], a, b, q, l;
    brk_mbc_defaults(&d);
    /* the defaults are what MB COMP was: the old test's numbers through the new path */
    q = mb_peak(60.0f, 0.05f, low, &d, 30000u, BRK_SR, 0, 0);
    l = mb_peak(60.0f, 0.25f, low, &d, 30000u, BRK_SR, gr, lvl);
    CHECK(l / q < 1.5f && l / q > 1.0f && gr[0] < 0.4f && lvl[0] > 0.2f && lvl[2] < 0.01f,
          "MB detail defaults: 14 dB more in, %.1f dB out; low reduced to %.2f, its level %.2f, the high's %.3f",
          20.0f * log10f(l / q), gr[0], lvl[0], lvl[2]);
    m = d;                               /* the ratio at 1:1: nothing pressed whatever the amount */
    m.ratio[MB_LOW] = 0.0f;
    l = mb_peak(60.0f, 0.25f, low, &m, 30000u, BRK_SR, gr, lvl);
    CHECK(fabsf(l - 0.25f) < 0.015f && gr[0] > 0.999f, "MB 1:1: the low untouched at full amount (%.3f, gain %.3f)",
          l, gr[0]);
    mb_peak(60.0f, 0.25f, low, &d, 30000u, BRK_SR, gr, lvl);
    q = gr[0];                           /* LIMIT: pressed harder than 8:1 */
    m = d;
    m.ratio[MB_LOW] = 1.0f;
    mb_peak(60.0f, 0.25f, low, &m, 30000u, BRK_SR, gr, lvl);
    CHECK(gr[0] < q * 0.8f, "MB LIMIT: the low pressed harder than at 8:1 (gain %.3f, %.3f)", gr[0], q);
    m = d;                               /* a band's gain: +12 dB on the low, nothing pressed */
    m.gain[MB_LOW] = 1.0f;
    a = mb_peak(60.0f, 0.05f, none, &m, 8000u, BRK_SR, 0, 0);
    CHECK(a > 0.18f && a < 0.22f, "MB LOW GAIN +12 dB: 60 Hz four times (%.3f from 0.05)", a);
    m = d;                               /* the output: -12 dB */
    m.out = 0.0f;
    a = mb_peak(1000.0f, 0.2f, none, &m, 4000u, BRK_SR, 0, 0);
    CHECK(a > 0.045f && a < 0.055f, "MB OUTPUT -12 dB: a quarter (%.3f from 0.2)", a);
    m = d;                               /* the solo: the low alone takes 60 Hz, leaves 8 kHz out */
    m.solo = 1u + MB_LOW;
    a = mb_peak(60.0f, 0.25f, none, &m, 8000u, BRK_SR, 0, 0);
    b = mb_peak(8000.0f, 0.25f, none, &m, 4000u, BRK_SR, 0, 0);
    CHECK(a > 0.2f && b < 0.01f, "MB SOLO LOW: 60 Hz through (%.3f), 8 kHz gone (%.4f)", a, b);
    m.solo = 1u + MB_HIGH;
    a = mb_peak(60.0f, 0.25f, none, &m, 8000u, BRK_SR, 0, 0);
    b = mb_peak(8000.0f, 0.25f, none, &m, 4000u, BRK_SR, 0, 0);
    CHECK(a < 0.01f && b > 0.2f, "MB SOLO HIGH: 60 Hz gone (%.4f), 8 kHz through (%.3f)", a, b);
    m = d;                               /* the low split moved up to 800 Hz: the low band takes 500 Hz */
    m.solo = 1u + MB_LOW;
    a = mb_peak(500.0f, 0.25f, none, &m, 4000u, BRK_SR, 0, 0);
    m.xlo = 1.0f;
    b = mb_peak(500.0f, 0.25f, none, &m, 4000u, BRK_SR, 0, 0);
    CHECK(a < 0.08f && b > 0.15f, "MB LOW X 200 Hz -> 800 Hz: 500 Hz in the low band %.3f -> %.3f", a, b);
    m = d;                               /* the attack: slow lets the onset through, fast holds it */
    m.att[MB_LOW] = 1.0f;
    a = mb_peak(60.0f, 0.25f, low, &m, 0u, 1500u, 0, 0);
    m.att[MB_LOW] = 0.0f;
    b = mb_peak(60.0f, 0.25f, low, &m, 0u, 1500u, 0, 0);
    CHECK(a > b * 1.5f, "MB ATTACK 100 ms lets the first 34 ms through (%.3f), 0.1 ms holds it (%.3f)", a, b);
    m = d;                               /* the release: after the tone stops, a fast one lets go sooner */
    {
        brk_fx_t p;
        uint32_t i, r;
        float g_fast = 0.0f, g_slow = 0.0f;
        for (r = 0; r < 2u; r++) {
            m.rel[MB_LOW] = r ? 1.0f : 0.0f;
            for (i = 0; i < BRK_SR; i++)
                buf[i] = i < BRK_SR / 2u ? 0.25f * sinf(6.2831853f * 60.0f * (float)i / (float)BRK_SR) : 0.0f;
            brk_fx_defaults(&p);
            brk_fx_slot_defaults(&p.slot[0], FXT_MBCOMP);
            p.slot[0].on = 1u;
            p.slot[0].p[0] = 1.0f;
            mb_fresh();
            brk_fx_set(&p);
            brk_fx_set_mbc(0u, &m);
            for (i = 0; i < BRK_SR / 2u + 4410u; i += BLOCK)   /* the tone, then 100 ms of nothing */
                brk_fx_process(buf + i, 0, 0, 0, 0, bl + i, br + i, BLOCK, 0u);
            brk_fx_mb_meter(0u, gr, lvl);
            if (r)
                g_slow = gr[0];
            else
                g_fast = gr[0];
        }
        CHECK(g_fast > 0.9f && g_slow < 0.6f, "MB RELEASE: 100 ms after, 10 ms has let go (%.2f), 1 s not (%.2f)",
              g_fast, g_slow);
    }
    m = d;                               /* the knee: 4 dB under the threshold, hard does nothing, soft starts */
    a = 0.0316f * 0.63f / 0.85f;         /* (-30 dB, -4 dB, the mid band's share of 1 kHz) */
    mb_peak(1000.0f, a, all, &m, 4000u, BRK_SR, gr, lvl);
    q = gr[1];
    m.knee = 1.0f;
    mb_peak(1000.0f, a, all, &m, 4000u, BRK_SR, gr, lvl);
    CHECK(q > 0.999f && gr[1] < 0.995f, "MB KNEE: under the threshold, hard %.3f, soft 12 dB %.3f", q, gr[1]);
    CHECK(brk_mb_reduce(-1.0f, 0.5f, 0.0f) == 0.0f && fabsf(brk_mb_reduce(2.0f, 0.5f, 0.0f) - 1.0f) < 1e-6f &&
          fabsf(brk_mb_reduce(3.0f, 0.5f, 4.0f) - 1.5f) < 1e-6f && brk_mb_reduce(0.0f, 0.5f, 4.0f) > 0.0f,
          "MB curve: none under, slope above, the knee between");
}


/* the extras (PRD A-49b): slot 0 holds `type` at p[], mix, with the extras x (0: the effect's defaults); buf (n samples)
 * through it into bl, br */
static void fx1(int type, float p0, float p1, float p2, float mix, const brk_fxx_t *x, uint32_t n)
{
    brk_fx_t p;
    brk_fxx_t d;
    uint32_t i;
    brk_fx_defaults(&p);
    brk_fx_slot_defaults(&p.slot[0], type);
    p.slot[0].on = 1u;
    p.slot[0].p[0] = p0;
    p.slot[0].p[1] = p1;
    p.slot[0].p[2] = p2;
    p.slot[0].mix = mix;
    mb_fresh();
    brk_fx_set(&p);
    brk_fxx_defaults(&d, type);
    brk_fx_set_fxx(0u, x ? x : &d);
    brk_fx_watch(0u);                    /* (slot 0's meters followed) */
    for (i = 0; i < n; i += BLOCK)
        brk_fx_process(buf + i, 0, 0, 0, 0, bl + i, br + i, n - i < BLOCK ? n - i : BLOCK, 0u);
}
static void tone_in(float hz, float amp, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        buf[i] = amp * sinf(6.2831853f * hz * (float)i / (float)BRK_SR);
}
static float peak_of(const float *b, uint32_t from, uint32_t to)
{
    float pk = 0.0f;
    uint32_t i;
    for (i = from; i < to; i++)
        if (fabsf(b[i]) > pk)
            pk = fabsf(b[i]);
    return pk;
}

static void test_fx_extras(void)
{
    uint32_t n = BRK_SR / 2u, t, j, v, i, ok = 1, bad_t = 0, bad_j = 0;
    brk_fxx_t x;
    brk_fx_meter_t m;
    float a, b;
    /* every effect, every extra at both ends, and every modulator shape at full depth: bounded, no NaN */
    for (i = 0; i < n; i++)              /* a loud, busy input: two tones and a click each beat */
        buf[i] = 0.5f * sinf(6.2831853f * 70.0f * (float)i / (float)BRK_SR) +
                 0.4f * sinf(6.2831853f * 3100.0f * (float)i / (float)BRK_SR) + (i % 11025u < 40u ? 0.6f : 0.0f);
    {
        static int16_t line[32768];      /* (the DELAY needs its line) */
        brk_fx_delay_buffer(line, 32768u);
    }
    for (t = 1; t < BRK_NFXT && ok; t++)
        for (j = 0; j < 4u + BRK_MOD_SHAPES && ok; j++)
            for (v = 0; v < 2u && ok; v++) {
                brk_fxx_defaults(&x, (int)t);
                if (j < 4u)
                    x.x[j] = (float)v;
                else {
                    x.x[FXX_SHAPE] = (float)(j - 4u) / (float)(BRK_MOD_SHAPES - 1u);
                    x.x[FXX_DEPTH] = (float)v;
                    x.x[FXX_RATE] = 1.0f;
                    x.x[FXX_TARGET] = (float)(j % 4u) / 3.0f;
                }
                fx1((int)t, 0.8f, 0.8f, 0.8f, 1.0f, &x, n);
                for (i = 0; i < n; i++)
                    if (!(fabsf(bl[i]) <= 1.0f) || !(fabsf(br[i]) <= 1.0f)) {
                        ok = 0;
                        bad_t = t;
                        bad_j = j;
                        break;
                    }
            }
    brk_fx_delay_buffer(0, 0u);
    CHECK(ok, "FX extras: every effect, every extra at both ends, every modulator: bounded (first bad: %s, %u)",
          ok ? "-" : BRK_FXT_NAME[bad_t], bad_j);
    /* FILTER 24 dB: a low-pass at 1 kHz takes more off 8 kHz than at 12 dB; SPREAD: the right brighter */
    tone_in(8000.0f, 0.25f, n);
    fx1(FXT_FILTER, 0.55f, 0.0f, 0.0f, 1.0f, 0, n);
    a = peak_of(bl, 8000u, n);
    brk_fxx_defaults(&x, FXT_FILTER);
    x.x[1] = 1.0f;
    fx1(FXT_FILTER, 0.55f, 0.0f, 0.0f, 1.0f, &x, n);
    b = peak_of(bl, 8000u, n);
    CHECK(b < a * 0.3f, "FILTER 24 dB: 8 kHz through a 1 kHz low-pass %.4f (12 dB %.4f)", b, a);
    brk_fxx_defaults(&x, FXT_FILTER);
    x.x[2] = 1.0f;
    tone_in(3000.0f, 0.25f, n);
    fx1(FXT_FILTER, 0.55f, 0.0f, 0.0f, 1.0f, &x, n);
    CHECK(peak_of(br, 8000u, n) > 2.0f * peak_of(bl, 8000u, n), "FILTER SPREAD: the right brighter (%.3f, left %.3f)",
          peak_of(br, 8000u, n), peak_of(bl, 8000u, n));
    /* EQ: the low shelf moved up to 400 Hz takes 300 Hz with it; LEVEL -12 dB a quarter */
    tone_in(300.0f, 0.05f, n);
    fx1(FXT_EQ, 1.0f, 0.5f, 0.5f, 0.5f, 0, n);
    a = peak_of(bl, 8000u, n);
    brk_fxx_defaults(&x, FXT_EQ);
    x.x[0] = 1.0f;
    fx1(FXT_EQ, 1.0f, 0.5f, 0.5f, 0.5f, &x, n);
    b = peak_of(bl, 8000u, n);
    CHECK(b > 1.6f * a, "EQ LOW FREQ 400 Hz: 300 Hz lifted %.3f (at 120 Hz %.3f)", b, a);
    brk_fxx_defaults(&x, FXT_EQ);
    x.x[3] = 0.0f;
    tone_in(1000.0f, 0.2f, n);
    fx1(FXT_EQ, 0.5f, 0.5f, 0.5f, 0.5f, &x, n);
    a = peak_of(bl, 4000u, n);
    CHECK(a > 0.045f && a < 0.055f, "EQ LEVEL -12 dB: a quarter (%.3f from 0.2)", a);
    /* CLIP OUTPUT -12 dB: the ceiling a quarter down */
    brk_fxx_defaults(&x, FXT_CLIP);
    x.x[1] = 0.0f;
    fx1(FXT_CLIP, 1.0f, 1.0f, 0.0f, 1.0f, &x, n);
    a = peak_of(bl, 4000u, n);
    CHECK(a > 0.24f && a < 0.26f, "CLIP OUTPUT -12 dB: held at a quarter (%.3f)", a);
    /* REVERB and DELAY WIDTH 0: the same both sides */
    for (i = 0; i < n; i++)
        buf[i] = i < 2000u ? 0.5f * sinf(6.2831853f * 440.0f * (float)i / (float)BRK_SR) : 0.0f;
    brk_fxx_defaults(&x, FXT_REVERB);
    x.x[0] = 0.0f;
    fx1(FXT_REVERB, 0.6f, 0.4f, 0.0f, 1.0f, &x, n);
    for (a = 0.0f, i = 3000u; i < n; i++)
        a += fabsf(bl[i] - br[i]);
    b = peak_of(bl, 3000u, n);
    CHECK(a < 1e-3f && b > 0.001f, "REVERB WIDTH 0: the tail rings (%.3f) the same left and right (%.5f apart)", b, a);
    brk_fxx_defaults(&x, FXT_DELAY);
    x.x[0] = 0.0f;
    {
        static int16_t line[32768];
        brk_fx_delay_buffer(line, 32768u);
        fx1(FXT_DELAY, 2.0f / 7.0f, 0.6f, 0.5f, 1.0f, &x, n);
        brk_fx_delay_buffer(0, 0u);
    }
    for (a = 0.0f, i = 3000u; i < n; i++)
        a += fabsf(bl[i] - br[i]);
    b = peak_of(bl, 3000u, n);
    CHECK(a < 1e-3f && b > 0.01f, "DELAY WIDTH 0: echoes (%.3f) the same left and right (%.5f apart)", b, a);
    /* PUNCH: 20:1 holds a loud tone nearer a quiet one than 1.5:1 */
    {
        float q[2], l[2];
        for (j = 0; j < 2u; j++) {
            brk_fxx_defaults(&x, FXT_PUNCH);
            x.x[0] = (float)j;
            tone_in(200.0f, 0.03f, n);
            fx1(FXT_PUNCH, 1.0f, 0.1f, 0.3f, 1.0f, &x, n);
            q[j] = peak_of(bl, 8000u, n);
            tone_in(200.0f, 0.3f, n);
            fx1(FXT_PUNCH, 1.0f, 0.1f, 0.3f, 1.0f, &x, n);
            l[j] = peak_of(bl, 8000u, n);
        }
        CHECK(l[1] / q[1] < 0.6f * l[0] / q[0], "PUNCH RATIO: 20 dB more in comes out %.1f dB louder at 20:1, %.1f at 1.5:1",
              20.0f * log10f(l[1] / q[1]), 20.0f * log10f(l[0] / q[0]));
    }
    /* MOD: a low-pass's cutoff swept by a sine at 1/16 makes a 2 kHz tone come and go; ENV follows the input */
    tone_in(2000.0f, 0.25f, BRK_SR);
    brk_fxx_defaults(&x, FXT_FILTER);
    x.x[FXX_DEPTH] = 1.0f;
    x.x[FXX_RATE] = 6.0f / 8.0f;
    fx1(FXT_FILTER, 0.5f, 0.0f, 0.0f, 1.0f, &x, BRK_SR);
    for (a = 1.0f, b = 0.0f, i = 0; i + 441u < BRK_SR; i += 441u) {   /* 10 ms windows: the quietest, the loudest */
        float w = i > 8000u ? peak_of(bl, i, i + 441u) : 0.5f;
        if (w < a) a = w;
        if (w > b) b = w;
    }
    CHECK(b > 0.15f && a < 0.03f, "MOD on FILTER's cutoff: 2 kHz comes and goes (%.3f .. %.3f)", a, b);
    brk_fxx_defaults(&x, FXT_DRIVE);
    x.x[FXX_SHAPE] = 1.0f;
    x.x[FXX_DEPTH] = 1.0f;
    tone_in(200.0f, 0.5f, n);
    fx1(FXT_DRIVE, 0.2f, 0.5f, 0.5f, 1.0f, &x, n);
    brk_fx_meter(0u, &m);
    a = m.mod;
    b = m.in;
    for (i = 0; i < n; i++)
        buf[i] = 0.0f;
    fx1(FXT_DRIVE, 0.2f, 0.5f, 0.5f, 1.0f, &x, n);
    brk_fx_meter(0u, &m);
    CHECK(a > 0.8f && b > 0.4f && m.mod < 0.05f && m.p[0] < 0.21f,
          "MOD ENV: loud %.2f (level in %.2f), silent %.2f; the drive back at %.2f", a, b, m.mod, m.p[0]);
}

/* the overload guard (PRD E-7): a render over 90 % bypasses the chain's last slot on; 2 s clear, it comes back */
static void test_overload(void)
{
    brk_fx_t p;
    uint32_t i, b;
    float during, after, before;
    tone_in(8000.0f, 0.25f, BLOCK);
    brk_fx_defaults(&p);
    brk_fx_slot_defaults(&p.slot[0], FXT_FILTER);   /* a low-pass at 100 Hz: 8 kHz gone while it is on */
    p.slot[0].on = 1u;
    p.slot[0].p[0] = 0.2f;
    mb_fresh();
    brk_fx_set(&p);
    for (b = 0; b < 40u; b++)
        brk_fx_process(buf, 0, 0, 0, 0, bl, br, BLOCK, 0u);
    before = peak_of(bl, 0u, BLOCK);
    brk_fx_overload();
    for (b = 0; b < 10u; b++)
        brk_fx_process(buf, 0, 0, 0, 0, bl, br, BLOCK, 0u);
    during = peak_of(bl, 0u, BLOCK);
    i = brk_fx_shed();
    for (b = 0; b < 400u; b++)           /* 2.3 s */
        brk_fx_process(buf, 0, 0, 0, 0, bl, br, BLOCK, 0u);
    after = peak_of(bl, 0u, BLOCK);
    CHECK(before < 0.01f && during > 0.2f && i == 1u && brk_fx_shed() == 0u && after < 0.01f,
          "OVERLOAD: the slot shed (8 kHz %.3f -> %.3f, %u shed), back after 2 s (%.3f, %u)", before, during, i, after,
          brk_fx_shed());
}

/* the snare and the hat (PRD K-10): each sounds on its own, in range, and dies away; the presets differ; a hit lands
 * on its sample; the snare's body is near its TUNE */
static void test_perc(void)
{
    static float o[BRK_SR / 2];
    perc_t p;
    uint32_t v, k, i, n = BRK_SR / 2, bounded = 1;
    perc_defaults(&p);
    for (v = 0; v <= PV_CLAP; v++)   /* (LOAF BREAKER: snare, hat, clap; PV_STAB empty) */
        for (k = 0; k < PERC_PRESETS; k++) {
            uint16_t at = 100u;
            uint8_t who = (uint8_t)(1u << v);
            float pk = 0.0f, tail = 0.0f, before = 0.0f;
            perc_preset(&p.v[v], v, k);
            perc_set(&p);
            perc_init();
            for (i = 0; i < n; i += BLOCK) {
                uint32_t m = n - i < BLOCK ? n - i : BLOCK;
                perc_render(o + i, m, &at, &who, i == 0 ? 1u : 0u);
            }
            for (i = 0; i < n; i++) {
                float a = fabsf(o[i]);
                if (i < 100u && a > before) before = a;
                if (a > pk) pk = a;
                if (i > n - 2205u && a > tail) tail = a;
            }
            if (!(pk > 0.1f && pk <= 1.0f && before == 0.0f && tail < pk * 0.2f)) {
                bounded = 0;
                printf("  perc %s %s: peak %.3f before %.4f tail %.3f\n", PERC_VOICE_NAME[v], PERC_PRESET_NAME[v][k], pk,
                       before, tail);
            }
            if (k == 0) {
                char name[24];
                snprintf(name, sizeof name, "perc_%s.wav", PERC_VOICE_NAME[v]);
                wav(name, o, o, n);
            }
        }
    CHECK(bounded, "snare and hat: every preset silent before its hit, in range, and gone in half a second");
    /* the snare's body alone (no noise, no drive) rings at its tune */
    perc_defaults(&p);
    p.v[PV_SNARE].snap = 0.0f;
    p.v[PV_SNARE].drive = 0.0f;
    p.v[PV_SNARE].decay = 1.0f;
    p.v[PV_SNARE].tune = 0.5f;
    p.v[PV_SNARE].tone = 0.0f;
    perc_set(&p);
    perc_init();
    perc_hit(PV_SNARE);
    for (i = 0; i < n; i += BLOCK)
        perc_render(o + i, n - i < BLOCK ? n - i : BLOCK, 0, 0, 0u);
    {                                    /* Goertzel: the energy at the tune against an octave and a half up */
        float want = perc_tune_hz(PV_SNARE, 0.5f), e[2];
        uint32_t f;
        for (f = 0; f < 2u; f++) {
            float w = 2.0f * cosf(6.2831853f * want * (f ? 2.9f : 1.0f) / (float)BRK_SR), a = 0.0f, b = 0.0f;
            for (i = 0; i < 8820u; i++) {
                float c = o[i] + w * a - b;
                b = a;
                a = c;
            }
            e[f] = a * a + b * b - w * a * b;
        }
        CHECK(e[0] > e[1] * 4.0f, "snare body at its tune (%.0f Hz): %.1f dB over 2.9x it", want,
              10.0f * log10f(e[0] / (e[1] + 1e-9f)));
    }
    {                                    /* the screen's shape of a hit: loud at its start, quiet by its end */
        perc_t ps;
        uint8_t px[66];
        uint32_t v2, c, pk;
        perc_defaults(&ps);
        for (v2 = 0; v2 <= PV_CLAP; v2++) {
            perc_shape(v2, &ps.v[v2], px, 66u, 400u, 30u);
            for (c = 0, pk = 0; c < 66u; c++)
                pk = px[c] > pk ? px[c] : pk;
            CHECK(pk >= 3u && px[65] < pk / 2u && (px[0] == pk || px[1] == pk || px[2] == pk),
                  "perc_shape %u: a hit at its start, then its tail (%u .. %u)", v2, pk, px[65]);
        }
    }
}

/* the kick (PRD K-*): its layers, its decay, its hits on their samples, the presets, the steps' events */
static float kick_buf[BRK_SR];
static float kick_run(const kick_t *k, uint32_t n, uint32_t hit_at)
{
    uint32_t i = 0;
    float peak = 0.0f;
    kick_set(k);
    kick_init();
    while (i < n) {
        uint32_t m = n - i < BLOCK ? n - i : BLOCK, j;
        uint16_t at = (uint16_t)(hit_at - i);
        kick_render(kick_buf + i, m, &at, hit_at >= i && hit_at < i + m ? 1u : 0u);
        for (j = 0; j < m; j++)
            if (fabsf(kick_buf[i + j]) > peak)
                peak = fabsf(kick_buf[i + j]);
        i += m;
    }
    return peak;
}
static float span_peak(uint32_t a, uint32_t b)
{
    float p = 0.0f;
    for (; a < b; a++)
        if (fabsf(kick_buf[a]) > p)
            p = fabsf(kick_buf[a]);
    return p;
}

static void test_kick(void)
{
    kick_t k, solo;
    uint32_t i, l, n = BRK_SR / 2u, zc = 0;
    float p, first = 0.0f, prev_peak = -1.0f;
    int differ = 0, bounded = 1;
    kick_defaults(&k);
    CHECK(sizeof(kick_t) == 136u, "kick_t is %u bytes (136)", (unsigned)sizeof(kick_t));
    p = kick_run(&k, n, 1000u);
    CHECK(span_peak(0, 1000u) == 0.0f, "kick: silent before its hit (%.4f)", span_peak(0, 1000u));
    CHECK(p > 0.4f && p <= 1.0f, "kick: a full hit (peak %.3f)", p);
    wav("kick_default.wav", kick_buf, kick_buf, n);
    p = kick_run(&k, BRK_SR, 0u);
    CHECK(span_peak(BRK_SR - 2205u, BRK_SR) < p * 0.1f, "kick: it decays (%.3f at the end of a second, %.3f peak)",
          span_peak(BRK_SR - 2205u, BRK_SR), p);
    for (l = 0; l < KICK_LAYERS; l++) {  /* each layer alone sounds */
        uint32_t o;
        solo = k;
        solo.intensity = 0.0f;
        for (o = 0; o < KICK_LAYERS; o++)
            solo.l[o].level = o == l ? 1.0f : 0.0f;
        p = kick_run(&solo, n, 0u);
        CHECK(p > 0.05f && p <= 1.0f, "kick: %s alone sounds (peak %.3f)", KICK_LAYER_NAME[l], p);
        for (o = 0; o < KICK_FX; o++) {  /* and through each of its effects, bounded */
            solo.l[l].fx = (uint8_t)o;
            solo.l[l].fa = solo.l[l].fb = 0.8f;
            p = kick_run(&solo, n / 4u, 0u);
            if (!(p <= 1.0f) || (o != KFX_RING && p < 0.01f))
                bounded = 0;
        }
    }
    CHECK(bounded, "kick: every layer through every effect sounds and stays in range");
    /* SUB's pitch: 30 Hz at 0, 90 at 1; after its drop, the zero crossings say so */
    solo = k;
    solo.intensity = 0.0f;
    for (l = 0; l < KICK_LAYERS; l++)
        solo.l[l].level = l == KL_SUB ? 1.0f : 0.0f;
    solo.l[KL_SUB].pitch = 0.5f;
    solo.l[KL_SUB].decay = 1.0f;
    solo.l[KL_SUB].tone = 0.0f;
    kick_run(&solo, n, 0u);
    for (i = BRK_SR / 10u; i < BRK_SR / 10u * 4u; i++)
        if (kick_buf[i - 1] < 0.0f && kick_buf[i] >= 0.0f)
            zc++;
    {
        float hz = (float)zc / 0.3f, want = 30.0f * powf(2.0f, 0.5f * 1.585f);
        CHECK(fabsf(hz - want) < want * 0.1f, "kick: SUB at pitch 0.5 is %.1f Hz (%.1f)", hz, want);
    }
    /* decay longer, tail longer */
    solo.l[KL_SUB].decay = 0.1f;
    kick_run(&solo, n, 0u);
    first = span_peak(BRK_SR / 5u, BRK_SR / 5u + 2205u);
    solo.l[KL_SUB].decay = 0.9f;
    kick_run(&solo, n, 0u);
    CHECK(span_peak(BRK_SR / 5u, BRK_SR / 5u + 2205u) > first * 4.0f, "kick: DECAY lengthens the tail (%.3f vs %.3f)",
          span_peak(BRK_SR / 5u, BRK_SR / 5u + 2205u), first);
    /* INTENSITY: more drive, more of the tail held up near the peak */
    {
        float clean, hard;
        k.intensity = 0.0f;
        kick_run(&k, n, 0u);
        clean = span_peak(BRK_SR / 10u, BRK_SR / 10u + 2205u);
        k.intensity = 1.0f;
        kick_run(&k, n, 0u);
        hard = span_peak(BRK_SR / 10u, BRK_SR / 10u + 2205u);
        CHECK(hard > clean * 1.5f, "kick: INTENSITY drives the body up (%.3f vs clean %.3f)", hard, clean);
        kick_defaults(&k);
    }
    /* the presets: all bounded, all different */
    for (l = 0; l < KICK_PRESETS; l++) {
        float e = 0.0f;
        char name[40];
        kick_preset(&k, l);
        p = kick_run(&k, n, 0u);
        for (i = 0; i < n; i++)
            e += kick_buf[i] * kick_buf[i];
        if (!(p <= 1.0f && p > 0.3f))
            bounded = 0;
        if (prev_peak >= 0.0f && fabsf(e - prev_peak) > 1.0f)
            differ++;
        prev_peak = e;
        snprintf(name, sizeof name, "kick_%u.wav", l);
        wav(name, kick_buf, kick_buf, n);
    }
    CHECK(bounded && differ == (int)KICK_PRESETS - 1, "kick: %u presets, in range and each its own (%d differ)",
          KICK_PRESETS, differ);
    /* kick_hit (a MIDI note): at the next render */
    kick_defaults(&k);
    kick_set(&k);
    kick_init();
    kick_hit();
    kick_render(kick_buf, BLOCK, 0, 0u);
    CHECK(span_peak(0, BLOCK) > 0.3f, "kick: kick_hit sounds at the next render (%.3f)", span_peak(0, BLOCK));
    /* a retrigger mid-kick: the kick sounding fades out under the new one, no step (SUB and PUNCH start at 0) */
    {
        uint16_t at = 100u;
        solo = k;
        solo.intensity = 0.0f;
        solo.l[KL_GRIT].level = solo.l[KL_CLICK].level = 0.0f;
        kick_run(&solo, BRK_SR / 5u, 0u);    /* 200 ms in */
        kick_render(kick_buf, BLOCK, &at, 1u);
        p = fabsf(kick_buf[100] - kick_buf[99]);
        CHECK(p < 0.03f && fabsf(kick_buf[99]) > 0.05f, "kick: a retrigger doesn't click (step %.3f, at %.3f)", p,
              kick_buf[99]);
    }
    /* the shape for the screen: loud first, quiet at the end */
    {
        uint8_t px[60];
        kick_shape(&k, px, 60u, 1000u, 40u);
        CHECK(px[1] > 20u && px[59] < px[1] / 2u, "kick shape: %u at the start, %u at the end", px[1], px[59]);
    }
    /* the steps' events: 16 a bar, their places 0..15, a step apart */
    {
        uint16_t off[8];
        uint8_t idx[8];
        uint32_t sl = brk_step_len_samples(), t, ne, total = 0, bad = 0, last = 0;
        fresh(1);
        brk_play(1);
        for (t = 0; t < sl * 16u; t += BLOCK) {
            brk_render(buf, BLOCK);
            ne = brk_step_events(off, idx, 8u);
            for (i = 0; i < ne; i++) {
                uint32_t at = t + off[i];
                if (at >= sl * 16u)
                    break;
                if (idx[i] != (uint8_t)total || (total && (at - last + 2u < sl || at - last > sl + 2u)))
                    bad++;
                last = at;
                total++;
            }
        }
        CHECK(total == 16u && !bad, "step events: %u a bar (16), %u out of place", total, bad);
    }
}

/* the overlay effects (ARP): nothing on passes the sound through as it is; each one changes it and stays bounded;
 * CUT silences, DIVE darkens over its sweep, RISE thins; let go, it fades back to the dry sound */
/* the ARP page's black-key effects (PRD B-55): pad voices after the chain, on the whole mix */
static uint32_t pad_mem[BRK_PAD_V * BRK_PAD_ST_BYTES / 4u];
static float pad_zero[BLOCK];
static void pad_run(uint32_t from, uint32_t n, int as_post)   /* buf[from..] through, into bl / br [from..] */
{
    uint32_t i, m;
    for (i = from; i < from + n; i += m) {
        m = from + n - i < BLOCK ? from + n - i : BLOCK;
        if (as_post)                     /* (the drums around the chain: joined after it) */
            brk_fx_process(pad_zero, 0, 0, 0, buf + i, bl + i, br + i, m, 0u);
        else
            brk_fx_process(buf + i, 0, 0, 0, 0, bl + i, br + i, m, 0u);
    }
}
static void pad_put(uint32_t v, int type, float p0, float mix, uint32_t on)
{
    brk_fxslot_t s;
    brk_fxx_t d;
    brk_fx_slot_defaults(&s, type);
    s.p[0] = p0;
    s.mix = mix;
    brk_fxx_defaults(&d, type);
    brk_fx_set_fxx(BRK_FX_SLOTS + v, &d);
    brk_fx_set_pad(v, &s, on);
}
static void test_pad_fx(void)
{
    brk_fx_t p;
    uint32_t i, v, t, ok;
    float dry, held, after, post, mb, tail, late;
    brk_fx_defaults(&p);                 /* the chain: all bypassed */
    mb_fresh();
    brk_fx_set(&p);
    brk_fx_pad_buffer(pad_mem);
    tone_in(8000.0f, 0.25f, BRK_SR);
    pad_run(0u, BRK_SR / 4u, 0);
    dry = peak_of(bl, BRK_SR / 8u, BRK_SR / 4u);
    pad_put(0u, FXT_FILTER, 0.2f, 1.0f, 1u);   /* a low-pass at ~100 Hz, held */
    pad_run(0u, BRK_SR / 4u, 0);
    held = peak_of(bl, BRK_SR / 8u, BRK_SR / 4u);
    CHECK(dry > 0.2f && held < 0.01f && (brk_fx_pad_busy() & 1u),
          "PAD FX: a low-pass pad held takes the 8 kHz away (%.3f -> %.4f)", dry, held);
    pad_put(0u, FXT_FILTER, 0.2f, 1.0f, 0u);   /* let go: back to the dry sound in a few ms */
    pad_run(0u, BRK_SR / 4u, 0);
    after = peak_of(bl, BRK_SR / 20u, BRK_SR / 4u);
    CHECK(after > dry * 0.97f && !(brk_fx_pad_busy() & 1u),
          "PAD FX: let go, the dry sound back (%.3f) and the voice free", after);
    tone_in(8000.0f, 0.25f, BRK_SR);
    pad_put(1u, FXT_FILTER, 0.2f, 1.0f, 1u);   /* on the whole mix: the drums around the chain too */
    pad_run(0u, BRK_SR / 4u, 1);
    post = peak_of(bl, BRK_SR / 8u, BRK_SR / 4u);
    pad_put(1u, FXT_FILTER, 0.2f, 1.0f, 0u);
    pad_put(2u, FXT_MBCOMP, 1.0f, 1.0f, 1u);   /* MB COMP is the chain's: on a pad it passes */
    pad_run(0u, BRK_SR / 4u, 0);
    mb = peak_of(bl, BRK_SR / 8u, BRK_SR / 4u);
    pad_put(2u, FXT_MBCOMP, 1.0f, 1.0f, 0u);
    CHECK(post < 0.01f && fabsf(mb - dry) < 0.01f, "PAD FX: on the drums after the chain too (%.4f); MB COMP passes (%.3f)",
          post, mb);
    for (i = 0; i < BRK_SR; i++)         /* a burst of tone, then silence: a REVERB pad's tail rings on after it */
        buf[i] = i < BRK_SR / 10u ? 0.4f * sinf(6.2831853f * 440.0f * (float)i / (float)BRK_SR) : 0.0f;
    pad_put(3u, FXT_REVERB, 0.3f, 0.6f, 1u);
    pad_run(0u, BRK_SR / 8u, 0);
    pad_put(3u, FXT_REVERB, 0.3f, 0.6f, 0u);
    pad_run(BRK_SR / 8u, BRK_SR / 2u - BRK_SR / 8u, 0);
    tail = peak_of(bl, BRK_SR / 4u, BRK_SR / 2u);
    t = brk_fx_pad_busy() >> 3 & 1u;
    for (i = 0; i < 40u; i++)            /* 10 s more */
        pad_run(BRK_SR / 2u, BRK_SR / 4u, 0);
    late = peak_of(bl, BRK_SR / 2u, BRK_SR * 3u / 4u);
    CHECK(tail > 0.002f && t && late < 0.001f && !(brk_fx_pad_busy() >> 3 & 1u),
          "PAD FX: a REVERB pad let go rings on (%.4f, busy %u), then quiet and free (%.5f)", tail, t, late);
    for (ok = 1u, t = FXT_FILTER; t < BRK_NFXT; t++) {   /* every effect, four voices at once, bounded */
        tone_in(220.0f, 0.5f, BRK_SR);
        for (v = 0; v < BRK_PAD_V; v++)
            pad_put(v, (int)((t + v - 1u) % (BRK_NFXT - 1u) + 1u), 0.8f, 1.0f, 1u);
        pad_run(0u, BRK_SR / 4u, 0);
        held = peak_of(bl, 0u, BRK_SR / 4u);
        if (!(held < 1.01f) || held != held)
            ok = 0u;
    }
    for (v = 0; v < BRK_PAD_V; v++)
        pad_put(v, FXT_EMPTY, 0.0f, 0.0f, 0u);
    CHECK(ok, "PAD FX: every effect on four pads at once stays in range");
    brk_fx_pad_buffer(0);
}

int main(int argc, char **argv)
{
    if (argc > 1)
        outdir = argv[1];
    test_straight();
    test_in_order();
    test_tempo_accuracy();
    test_free_play();
    test_quantised_key();
    test_hold_loops();
    test_key_loops();
    test_cloud();
    test_padev();
    test_keystep();
    test_clock();
    test_keep_length();
    test_gate();
    test_swap();
    test_snap();
    test_reverb();
    test_stop();
    test_delay_slices();
    test_eq_tape();
    test_mb_clip();
    test_mb_detail();
    test_fx_extras();
    test_overload();
    test_dj_break();
    test_kick();
    test_perc();
    test_generator();
    test_pads();
    test_fx();
    test_adpcm();
    test_pad_settings();
    test_dub();
    test_styles();
    test_pad_fx();
    printf("%d of %d checks passed\n", checks - fails, checks);
    return fails ? 1 : 0;
}
