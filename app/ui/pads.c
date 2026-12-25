/* SPDX-License-Identifier: MPL-2.0 */
/* CHOPPAH: the black-key pads: their own settings (K1-K4 while held) and their animations. (Part of app.c's unity:
 * included there in order.) */

/* -------------------------------------------------- the pads' own settings --- */
/* what K1-K4 tune while a pad is held, by pad (brk.h PAD_*); 0: that knob does nothing for it */
static const char *const PAD_KNOB[BRK_NPADS][4] = {
    {"RATE", "DECAY", "PITCH", "LEVEL"}, {"RATE", "DECAY", "PITCH", "LEVEL"}, {"RATE", "DECAY", "PITCH", "LEVEL"},
    {"SPEED", 0, 0, 0}, {"LENGTH", "PITCH", 0, 0}, {"SPEED", 0, 0, 0}, {"STOP", "SPIN UP", 0, 0},
    {"RATE", "LENGTH", 0, 0}, {"AMOUNT", "PITCH", 0, 0}, {"TARGET", "RESO", "SPEED", 0},
    {"TIME", "FEEDBACK", "TONE", "MIX"}};
static const char *const PAD_TITLE[BRK_NPADS] = {"ROLL", "ROLL", "ROLL", "REVERSE", "FREEZE", "HALF SPEED",
                                                  "TAPE STOP", "GATE", "RANDOM", "FILTER", "DUB"};
/* (BREAK KAP FM-1, 25 Dec 2026) HALF's STRETCH and FREEZE's GLITCH, CHOPPAH 2.0's; K4, held, is the MODE and
 * K1-K3 are the mode's own */
static const char *const PAD_KNOB_X[2][4] = {{"RATE", "DOWN", "BACK", "MODE"}, {"GRID", "AMOUNT", "PATTERN", "MODE"}};
static int pad_x(int pad)                /* the pad's other mode: 0 STRETCH, 1 GLITCH; -1 as ever */
{
    return pad == PAD_HALF && set.pmode.half_mode ? 0 : pad == PAD_FREEZE && set.pmode.frz_mode ? 1 : -1;
}
static const char *pad_title(int pad)
{
    int x = pad_x(pad);
    return x == 0 ? "STRETCH" : x > 0 ? "GLITCH" : PAD_TITLE[pad];
}
static const char *pad_knob_name(int pad, int k)
{
    int x = pad_x(pad);
    return x >= 0 ? PAD_KNOB_X[x][k] : k == 3 && (pad == PAD_HALF || pad == PAD_FREEZE) ? "MODE" : PAD_KNOB[pad][k];
}
static const char *const FRZ_LEN_NAME[4] = {"SLICE", "1/2", "1/4", "1/8"};

/* -1..1 as the DJ filter's frequency: "LP 340HZ" / "HP 1.2K" */
static void dj_text(float dj, char *t)
{
    float hz = dj > 0.0f ? 20.0f * brk_exp2f(dj * 8.2f) : 18000.0f * brk_exp2f(dj * 7.8f);
    t[0] = 0;
    text_cat(t, dj > 0.0f ? "HP " : "LP ");
    if (hz >= 1000.0f) {
        tenths_text((int32_t)(hz / 100.0f), t + 3);
        text_cat(t, "K");
    } else {
        int_text((int32_t)hz, t + 3);
        text_cat(t, "HZ");
    }
}

/* the roll's decay: "DOWN 20%" each repeat quieter, "UP 20%" a swell, "OFF" */
static void roll_decay_text(float dc, char *t)
{
    char v[8];
    t[0] = 0;
    if (dc > -0.01f && dc < 0.01f) {
        text_cat(t, "OFF");
        return;
    }
    text_cat(t, dc > 0.0f ? "DOWN " : "UP ");
    pct_text(dc > 0.0f ? dc : -dc, v);
    text_cat(t, v);
}

static void pad_knob_value(int pad, int k, char *t)
{
    const brk_padset_t *p = &set.pads;
    const brk_fx_t *f = &set.fx;
    const brk_padmode_t *m = &set.pmode;
    int x = pad_x(pad);
    t[0] = 0;
    if (k == 3 && (pad == PAD_HALF || pad == PAD_FREEZE)) {
        text_cat(t, pad == PAD_HALF && x < 0 ? "HALF" : pad_title(pad));
        return;
    }
    if (x == 0) {
        if (k == 0) {
            t[0] = 'X';
            int_text(BRK_STR_RATE[m->str_rate % BRK_STR_RATES], t + 1);
        } else
            text_cat(t, BRK_STR_TIME_NAME[(k == 1 ? m->str_time : m->str_back) % BRK_STR_TIMES]);
        return;
    }
    if (x == 1) {
        if (k == 0) text_cat(t, m->glt_grid == 0u ? "1/16" : m->glt_grid == 1u ? "1/8" : "1/4");
        else if (k == 1) pct_text((float)m->glt_amt * 0.01f, t);
        else int_text(m->glt_pat + 1, t);
        return;
    }
    switch (pad <= PAD_ROLL32 ? 0 : pad) {
    case 0:
        if (k == 0) text_cat(t, BRK_ROLL_DIV_NAME[p->roll_div[pad] % BRK_ROLL_DIVS]);
        else if (k == 1) roll_decay_text(p->roll_decay, t);
        else if (k == 2) signed_tenths(p->roll_pitch, "ST", t);
        else pct_text((float)(p->roll_level ? p->roll_level : 100u) * 0.01f, t);
        break;
    case PAD_REVERSE: times_text(p->rev_speed, t); break;
    case PAD_FREEZE:
        if (k == 0) text_cat(t, FRZ_LEN_NAME[p->frz_len & 3u]);
        else signed_tenths(p->frz_pitch, "ST", t);
        break;
    case PAD_HALF: times_text(p->half_speed, t); break;
    case PAD_TAPESTOP:
        if (k == 0)
            signed_tenths(p->stop_beats, " BT", t);
        else
            signed_tenths(p->spin_steps, " ST", t);
        if (t[0] == '+') {               /* (no sign: always positive) */
            uint32_t j = 0;
            do
                t[j] = t[j + 1];
            while (t[j++]);
        }
        break;
    case PAD_GATE:
        if (k == 0) text_cat(t, BRK_GATE_DIV_NAME[p->gate_div % BRK_GATE_DIVS]);
        else pct_text(p->gate_len, t);
        break;
    case PAD_RANDOM:
        if (k == 0) pct_text(p->rnd_amount, t);
        else { int_text((int32_t)p->rnd_pitch, t); text_cat(t, "ST"); }
        break;
    case PAD_FILTER:
        if (k == 0) dj_text(f->flt_target, t);
        else if (k == 1) pct_text(f->flt_res, t);
        else pct_text(f->flt_speed, t);
        break;
    case PAD_DUB:                        /* with a DELAY in the chain, the pad throws into it: its settings */
        if (delay_slot() >= 0) fx_value((uint32_t)delay_slot(), k, t);
        else if (k == 0) text_cat(t, BRK_DUB_DIV_NAME[f->dub_div % BRK_DUB_DIVS]);
        else pct_text(k == 1 ? f->dub_fb : k == 2 ? f->dub_tone : f->dub_mix, t);
        break;
    default: break;
    }
}

static void pad_knob_turn(int pad, int k, int32_t d)
{
    brk_padset_t *p = &set.pads;
    brk_fx_t *f = &set.fx;
    char t[16];
    if (pad < 0 || pad >= BRK_NPADS || k < 0 || k > 3 || !pad_knob_name(pad, k))
        return;
    ui.zk = (uint8_t)k;                  /* (ZOOM shows it) */
    if (pad == PAD_HALF || pad == PAD_FREEZE) {
        brk_padmode_t *m = &set.pmode;
        int x = pad_x(pad);
        uint8_t *v = 0;
        int32_t hi = 0;
        if (k == 3) { v = pad == PAD_HALF ? &m->half_mode : &m->frz_mode; hi = 1; }
        else if (x == 0) { v = k == 0 ? &m->str_rate : k == 1 ? &m->str_time : &m->str_back; hi = k ? BRK_STR_TIMES - 1 : BRK_STR_RATES - 1; }
        else if (x == 1) { v = k == 0 ? &m->glt_grid : k == 1 ? &m->glt_amt : &m->glt_pat; hi = k == 0 ? 2 : k == 1 ? 100 : 31; }
        if (v) {
            *v = (uint8_t)clamp((int32_t)*v + (hi == 100 ? 5 * d : d), 0, hi);
            pad_knob_value(pad, k, t);
            app_say(pad_knob_name(pad, k), t);
            changed();
            return;
        }
    }
    switch (pad <= PAD_ROLL32 ? 0 : pad) {
    case 0:
        if (k == 0) p->roll_div[pad] = (uint8_t)clamp((int32_t)p->roll_div[pad] + d, 0, BRK_ROLL_DIVS - 1);
        else if (k == 1) p->roll_decay = knob_f(p->roll_decay, d, 0.02f, -0.9f, 0.9f);
        else if (k == 2) {               /* 0.1 a detent, 0.5 turned fast (a run of detents < 40 ms apart) */
            static uint32_t last, run;
            uint32_t now = plat_ms();
            float v;
            run = now - last < 40u ? run + 1u : 0u;
            last = now;
            v = knob_f(p->roll_pitch, d, run >= 3u || d > 2 || d < -2 ? 0.5f : 0.1f, -12.0f, 12.0f);
            p->roll_pitch = (float)(int32_t)(v * 10.0f + (v < 0.0f ? -0.5f : 0.5f)) * 0.1f;   /* (on the tenth) */
        }
        else p->roll_level = (uint8_t)clamp((int32_t)(p->roll_level ? p->roll_level : 100u) + d * 5, 5, 100);
        break;
    case PAD_REVERSE: p->rev_speed = knob_f(p->rev_speed, d, 0.05f, 0.5f, 2.0f); break;
    case PAD_FREEZE:
        if (k == 0) p->frz_len = (uint8_t)clamp((int32_t)p->frz_len + d, 0, 3);
        else p->frz_pitch = knob_f(p->frz_pitch, d, 1.0f, -12.0f, 12.0f);
        break;
    case PAD_HALF: p->half_speed = knob_f(p->half_speed, d, 0.05f, 0.25f, 0.75f); break;
    case PAD_TAPESTOP:
        if (k == 0) p->stop_beats = knob_f(p->stop_beats, d, 0.25f, 0.25f, 4.0f);
        else p->spin_steps = knob_f(p->spin_steps, d, 0.25f, 0.25f, 8.0f);
        break;
    case PAD_GATE:
        if (k == 0) p->gate_div = (uint8_t)clamp((int32_t)p->gate_div + d, 0, BRK_GATE_DIVS - 1);
        else p->gate_len = knob_f(p->gate_len, d, 0.05f, 0.1f, 0.9f);
        break;
    case PAD_RANDOM:
        if (k == 0) p->rnd_amount = knob_f(p->rnd_amount, d, 0.05f, 0.0f, 1.0f);
        else p->rnd_pitch = knob_f(p->rnd_pitch, d, 1.0f, 0.0f, 12.0f);
        break;
    case PAD_FILTER:
        if (k == 0) f->flt_target = knob_f(f->flt_target, d, 0.04f, -1.0f, 1.0f);
        else if (k == 1) f->flt_res = knob_f(f->flt_res, d, 0.02f, 0.0f, 0.95f);
        else f->flt_speed = knob_f(f->flt_speed, d, 0.02f, 0.0f, 1.0f);
        break;
    case PAD_DUB:
        if (delay_slot() >= 0) {         /* the DELAY slot's own settings */
            fx_knob_turn((uint32_t)delay_slot(), k, d);
            return;
        }
        if (k == 0) f->dub_div = (uint8_t)clamp((int32_t)f->dub_div + d, 0, BRK_DUB_DIVS - 1);
        else if (k == 1) f->dub_fb = knob_f(f->dub_fb, d, 0.02f, 0.0f, 0.95f);
        else if (k == 2) f->dub_tone = knob_f(f->dub_tone, d, 0.02f, 0.0f, 1.0f);
        else f->dub_mix = knob_f(f->dub_mix, d, 0.02f, 0.0f, 1.0f);
        break;
    default: break;
    }
    pad_knob_value(pad, k, t);
    app_say(pad_knob_name(pad, k), t);
    changed();
}

/* ---------------------------------------------------------- pad pictures --- */
#define FX_Y 90                          /* the held pad's strip: 240 x 96 where the slice blocks are (its
                                          * picture now: ZOOM, below) */
#define FX_MID 58                        /* (keys.c: its waveform's centre line, in the strip) */
#define FX_BAND 48                       /* drawn in two bands of 48 rows (the canvas holds 60) */

/* ------------------------------------------------------- a pad held: ZOOM --- */
/* the lo-fi LCD (PRD A-80): a pad held has the whole screen in cream amber, its name in big pixels, its picture (16 x
 * 16 pixels of 6 on the screen's own grid) moving as the effect does, the knob turned last (K1-K4) with its value and
 * bar, the four knobs under it. The title and the foot are drawn when they change, the picture about 20 times a
 * second (main.c app_frame) */
#define Z_BG (ui.rec ? RGB(222, 64, 48) : RGB(234, 178, 98))     /* REC on: red (BREAK KAP FM-1) */
#define Z_DIM (ui.rec ? RGB(204, 52, 38) : RGB(220, 162, 84))   /* the LCD's grid */
#define Z_INK (ui.rec ? RGB(42, 8, 6) : RGB(43, 27, 12))
#define Z_K 6                            /* a picture's pixel on the screen */
#define Z_X 72                           /* the picture: 96 x 96 from here (on the grid) */
#define Z_Y 66
static const char *foot_knob(uint32_t i, char *t);    /* (main.c: K1-K4's name and value) */
static uint32_t z_hash(uint32_t x, uint32_t y, uint32_t n)
{
    uint32_t h = x * 73856093u ^ y * 19349663u ^ n * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return (h ^ h >> 15) & 1023u;
}
static const uint8_t Z_DICE[6][6] = {     /* a die's faces: its pips, x << 4 | y (top left of each 2 x 2) */
    {0x77}, {0x44, 0xAA}, {0x44, 0x77, 0xAA}, {0x44, 0xAA, 0x4A, 0xA4}, {0x44, 0xAA, 0x4A, 0xA4, 0x77},
    {0x43, 0x47, 0x4B, 0xA3, 0xA7, 0xAB}};
static float z_filt(float x, float c) { return x < c ? 4.0f : 4.0f + (x - c) * (x - c) * 0.6f; }
static const brk_status_t *z_st;           /* (draw_zoom's) */
static int z_pix(int pad, int x, int y, uint32_t now)   /* the picture's pixel x, y (0..15) lit */
{
    int X = 2 * x - 15, Y = 2 * y - 15, aX = X < 0 ? -X : X, aY = Y < 0 ? -Y : Y, i;
    if (pad_x(pad) == 0) {               /* STRETCH: the wave drawn out as the ratio grows */
        float s = z_st->stretch, a;
        a = brk_sin_turns((float)X * 0.07f / (s > 1.0f ? 1.0f + (s - 1.0f) * 0.35f : 1.0f) + (float)(now % 2000u) * 0.0005f);
        a = a * 4.5f - (float)Y * 0.5f;
        return (a > -1.6f && a < 1.6f) || y == 0 || y == 15;
    }
    if (pad_x(pad) > 0) {                /* GLITCH: the picture torn in bands, as the part's treatment goes */
        uint32_t k = z_st->glt ? z_st->glt_kind : 0u, h = z_hash((uint32_t)y / 2u, k, k ? now / 60u : 0u);
        int xx = x + (k ? (int)(h % 7u) - 3 : 0);
        return y > 0 && y < 15 && xx >= 3 && xx <= 12 && (k == GK_CRUSH ? ((xx / 3 + y / 3) & 1) : (y / 2 + xx / 5) % 2 == 0);
    }
    switch (pad <= PAD_ROLL32 ? 0 : pad) {
    case 0: {                            /* bars repeating, as fine as the roll's rate, running */
        uint32_t dv = set.pads.roll_div[pad] % BRK_ROLL_DIVS;
        int p = dv < 5u ? 16 >> dv : 8 >> (dv - 5u);
        if (p < 2)
            p = 2;
        return x >= 1 && x <= 14 && y >= 3 && y <= 12 && (x + (int)(now / 62u)) % p < p / 2;
    }
    case PAD_REVERSE: {                  /* an arrow going back */
        int xx = (x + (int)(now / 83u)) % 16;
        return (xx >= 6 && xx <= 14 && aY < 3) || (xx >= 1 && xx <= 7 && aY <= 2 * xx - 1);
    }
    case PAD_FREEZE:                     /* a snowflake, glittering */
        if (X * X + Y * Y > 213)
            return 0;
        return aX <= 1 || aY <= 1 || x == y || x + y == 15 || z_hash((uint32_t)x, (uint32_t)y, now / 125u) < 110u;
    case PAD_HALF: {                     /* a square, then half of it */
        int m = aX > aY ? aX : aY;
        return (now / 110u) & 1u ? m >= 13 : m <= 7;
    }
    case PAD_TAPESTOP: {                 /* two reels, turning as the tape does */
        int c, f = (int)(ui.reel * 8.0f) & 1;
        for (c = 4; c <= 11; c += 7) {
            int dx = x - c, dy = y - 6, d = dx * dx + dy * dy;
            if (d >= 13 && d <= 20)
                return 1;
            if (d >= 2 && d <= 12 && (f ? dx == dy || dx == -dy : dx == 0 || dy == 0))
                return 1;
        }
        return (y == 12 && x >= 1 && x <= 14) || (y == 11 && (x == 1 || x == 14));
    }
    case PAD_GATE:                       /* blocks chopped on and off */
        return x >= 2 && x <= 12 && (x - 2) % 4 < 3 && y >= 3 && y <= 12 && ((x - 2) / 4 + (int)(now / 125u)) % 2 == 0;
    case PAD_RANDOM: {                   /* a die rolling */
        const uint8_t *f = Z_DICE[z_hash(1u, 2u, now / 140u) % 6u];
        if (((x == 1 || x == 14) && y >= 1 && y <= 14) || ((y == 1 || y == 14) && x >= 1 && x <= 14))
            return 1;
        for (i = 0; i < 6 && f[i]; i++)
            if (x >= f[i] >> 4 && x <= (f[i] >> 4) + 1 && y >= (f[i] & 15) && y <= (f[i] & 15) + 1)
                return 1;
        return 0;
    }
    case PAD_FILTER: {                   /* a low-pass curve, its corner sweeping */
        uint32_t ph = now / 16u % 200u;
        float c = 2.0f + 10.0f * (float)(ph < 100u ? ph : 200u - ph) * 0.01f, a = z_filt((float)x, c),
              b = z_filt((float)x + 0.99f, c), fy = (float)y;
        return y == 14 || (y < 14 && fy >= (a < b ? a : b) - 0.5f && fy <= (a > b ? a : b) + 0.5f);
    }
    case PAD_DUB: {                      /* echoes going out in rings */
        float r2 = (float)(X * X + Y * Y) * 0.25f, ph = (float)(now % 600u) * 0.005f;
        if (r2 < 2.56f)
            return 1;
        for (i = 0; i < 3; i++) {
            float k = 2.5f + 3.0f * (float)i + ph, lo = k - 0.55f, hi = k + 0.55f;
            if (k < 8.0f && r2 > lo * lo && r2 < hi * hi)
                return 1;
        }
        return 0;
    }
    default: return 0;
    }
}
static float z_frac(int pad, int k)      /* K1-K4's setting along its range (0..1; -1: no bar) */
{
    const brk_padset_t *p = &set.pads;
    const brk_fx_t *f = &set.fx;
    const brk_padmode_t *m = &set.pmode;
    int x = pad_x(pad);
    if (k == 3 && (pad == PAD_HALF || pad == PAD_FREEZE))
        return x >= 0 ? 1.0f : 0.0f;
    if (x == 0)
        return k == 0 ? (float)m->str_rate / (float)(BRK_STR_RATES - 1u)
                      : (float)(k == 1 ? m->str_time : m->str_back) / (float)(BRK_STR_TIMES - 1u);
    if (x == 1)
        return k == 0 ? (float)m->glt_grid * 0.5f : k == 1 ? (float)m->glt_amt * 0.01f : (float)m->glt_pat / 31.0f;
    switch (pad <= PAD_ROLL32 ? 0 : pad) {
    case 0: return k == 0 ? (float)(p->roll_div[pad] % BRK_ROLL_DIVS) / (float)(BRK_ROLL_DIVS - 1u)
                   : k == 1 ? (p->roll_decay + 0.9f) / 1.8f : k == 2 ? (p->roll_pitch + 12.0f) / 24.0f
                   : (float)(p->roll_level ? p->roll_level : 100u) * 0.01f;
    case PAD_REVERSE: return (p->rev_speed - 0.5f) / 1.5f;
    case PAD_FREEZE: return k == 0 ? (float)(p->frz_len & 3u) / 3.0f : (p->frz_pitch + 12.0f) / 24.0f;
    case PAD_HALF: return (p->half_speed - 0.25f) * 2.0f;
    case PAD_TAPESTOP: return k == 0 ? (p->stop_beats - 0.25f) / 3.75f : (p->spin_steps - 0.25f) / 7.75f;
    case PAD_GATE: return k == 0 ? (float)(p->gate_div % BRK_GATE_DIVS) / (float)(BRK_GATE_DIVS - 1u)
                          : (p->gate_len - 0.1f) / 0.8f;
    case PAD_RANDOM: return k == 0 ? p->rnd_amount : p->rnd_pitch / 12.0f;
    case PAD_FILTER: return k == 0 ? (f->flt_target + 1.0f) * 0.5f : k == 1 ? f->flt_res / 0.95f : f->flt_speed;
    case PAD_DUB:
        if (delay_slot() >= 0)
            return -1.0f;
        return k == 0 ? (float)(f->dub_div % BRK_DUB_DIVS) / (float)(BRK_DUB_DIVS - 1u) : k == 1 ? f->dub_fb / 0.95f
               : k == 2 ? f->dub_tone : f->dub_mix;
    default: return -1.0f;
    }
}
static void z_upper(char *s)
{
    for (; *s; s++)
        if (*s >= 'a' && *s <= 'z')
            *s = (char)(*s - 32);
}
static void z_begin(int32_t s)           /* a strip of ZOOM: cream, the LCD's grid */
{
    int32_t x, y;
    cv_begin(240, 60, Z_BG);
    cv_oy = -s;
    for (x = Z_X % Z_K - 1 + Z_K; x < 240; x += Z_K)
        cv_rect(x, s, 1, 60, Z_DIM);
    for (y = s; y < s + 60; y++)
        if ((y - Z_Y) % Z_K == Z_K - 1 || (y < Z_Y && (Z_Y - y) % Z_K == 1))
            cv_rect(0, y, 240, 1, Z_DIM);
}
static void z_foot(const char *const *kn, char (*kv)[16], float fr)   /* the knob shown, its bar; K1-K4 */
{
    uint32_t i;
    if (kn[ui.zk]) {
        cv_text(8, 172, &FONT_M, kn[ui.zk], Z_INK);
        cv_text(232 - text_w(&FONT_M, kv[ui.zk]), 172, &FONT_M, kv[ui.zk], Z_INK);
        cv_rect(8, 206, 224, 2, Z_INK);
        if (fr >= 0.0f)
            cv_rect(8, 201, (int32_t)(224.0f * (fr > 1.0f ? 1.0f : fr) + 0.5f), 7, Z_INK);
    }
    for (i = 0; i < 4u; i++) {
        char k[3] = {'K', (char)('1' + i), 0};
        int32_t x = 8 + (int32_t)i * 58;
        if (!kn[i])
            continue;
        if (i == ui.zk) {
            cv_rect(x - 3, 217, 22, 16, Z_INK);
            cv_text(x, 219, &FONT_T, k, Z_BG);
        } else
            cv_text(x, 219, &FONT_T, k, Z_INK);
    }
}
static uint32_t z_knobs(const char **kn, char (*kv)[16], uint32_t sig)   /* K1-K4 now; the signature with the shown */
{
    uint32_t i;
    for (i = 0; i < 4u; i++) {
        kn[i] = foot_knob(i, kv[i]);
        z_upper(kv[i]);
    }
    if (!kn[ui.zk & 3u])
        ui.zk = 0u;
    for (i = 0; kv[ui.zk][i]; i++)
        sig = sig * 31u + (uint8_t)kv[ui.zk][i];
    return (sig * 31u + ui.zk) * 2u + ui.rec;   /* (REC turns it red: drawn again) */
}
static void draw_zoom(int pad, const brk_status_t *st, uint32_t now)
{
    char t[24], v[16], kv[4][16];
    const char *kn[4];
    uint32_t sig = 0u, i, held = 0u, full = pad != ui.zpad;
    int32_t s, x, y;
    z_st = st;
    t[0] = 0;
    text_cat(t, pad_title(pad));
    if (pad <= PAD_ROLL32) {
        text_cat(t, " ");
        text_cat(t, BRK_ROLL_DIV_NAME[set.pads.roll_div[pad] % BRK_ROLL_DIVS]);
    }
    z_upper(t);
    for (i = 0; i < BRK_NPADS; i++)
        held += st->pads >> i & 1u;
    held = held > 1u ? held - 1u : 0u;  /* the others held with it */
    for (i = 0; t[i]; i++)
        sig = sig * 31u + (uint8_t)t[i];
    sig = z_knobs(kn, kv, sig) + 8u * held;
    if (sig != ui.zsig)
        full = 1u;
    for (s = 0; s < 240; s += 60) {
        if (!full && (s == 0 || s == 180))
            continue;                    /* the title, the foot: only when they change */
        z_begin(s);
        cv_text(8, 12, &FONT_L, t, Z_INK);
        if (held) {
            v[0] = '+';
            int_text((int32_t)held, v + 1);
            cv_text(232 - text_w(&FONT_L, v), 12, &FONT_L, v, Z_INK);
        }
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++)
                if (z_pix(pad, (int)x, (int)y, now))
                    cv_rect(Z_X + x * Z_K, Z_Y + y * Z_K, Z_K - 1, Z_K - 1, Z_INK);
        z_foot(kn, kv, z_frac(pad, ui.zk));
        cv_oy = 0;
        cv_blit(0, (uint32_t)s);
    }
    ui.zpad = (int8_t)pad;
    ui.zsig = sig;
}
