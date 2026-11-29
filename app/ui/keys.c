/* SPDX-License-Identifier: MPL-2.0 */
/* CHOPPAH: the white keys: each key's loop and slice effect (K1-K4 while held), and the held key's view. (Part of
 * app.c's unity: included there in order.) */

/* ------------------------------------------------- the white keys' own loops --- */
static const char *const KEY_KNOB[4] = {"LENGTH", "PITCH", "START", "MODE"};
static const char *const SLX_KNOB[4] = {"EFFECT", "AMOUNT", "TONE", "LEVEL"};
static const char *const SLX_TAG[BRK_SLX] = {"", "LP", "HP", "CR", "DR", "RM", "EC", "VB"};
/* a key in CLOUD mode (PRD A-85): its other layer is the cloud's sound (all CLOUD keys share it) */
static const char *const CLD_KNOB[4] = {"SIZE", "SCATTER", "DRIFT", "TEXTURE"};
static int key_cloud(int key) { return set.keys[key & 15].mode == KEY_CLOUD; }
static const char *const *key_knobs(int key)   /* K1-K4's names on the key held, this layer */
{
    return !ui.key_layer ? KEY_KNOB : key_cloud(key) ? CLD_KNOB : SLX_KNOB;
}
static const char *key_layer_name(int key) { return key_cloud(key) ? "CLOUD" : "SLICE FX"; }
static uint8_t *cloud_val(int k)
{
    return k == 0 ? &set.cloud.size : k == 1 ? &set.cloud.scatter : k == 2 ? &set.cloud.drift : &set.cloud.texture;
}
static void cloud_knob_value(int k, char *t)
{
    t[0] = 0;
    if (k == 0) {                        /* SIZE: 10 ms * 50^(size/100) */
        int_text((int32_t)(10.0f * brk_exp2f((float)set.cloud.size * (5.644f / 100.0f)) + 0.5f), t);
        text_cat(t, " MS");
    } else
        pct_text((float)*cloud_val(k & 3) * 0.01f, t);
}

/* a key's other layer (a key held, FX): its slice's own effect, amount, tone (the filters' resonance, RING's mix)
 * and level */
static void slx_knob_value(int key, int k, char *t)
{
    const brk_slicefx_t *f = &set.slx[key & 15];
    t[0] = 0;
    if (key_cloud(key)) {
        cloud_knob_value(k, t);
        return;
    }
    if (k == 0)
        text_cat(t, BRK_SLX_NAME[f->type < BRK_SLX ? f->type : 0]);
    else if (k == 1)
        pct_text(f->type == SLX_OFF ? 0.0f : (float)f->amount * 0.01f, t);
    else if (k == 2) {
        if (f->type == SLX_LOPASS || f->type == SLX_HIPASS || f->type == SLX_RING)
            pct_text((float)f->tone * 0.01f, t);
        else
            text_cat(t, "-");
    } else
        pct_text((float)f->level * 0.01f, t);
}

static void slx_knob_turn(int key, int k, int32_t d)
{
    brk_slicefx_t *f = &set.slx[key & 15];
    char t[16];
    if (key_cloud(key) && k >= 0 && k < 4) {
        uint8_t *c = cloud_val(k);
        *c = (uint8_t)clamp((int32_t)*c + d * 2, 0, 100);
    } else if (k == 0)
        f->type = (uint8_t)clamp((int32_t)f->type + (d > 0 ? 1 : -1), 0, BRK_SLX - 1);
    else if (k == 1)
        f->amount = (uint8_t)clamp((int32_t)f->amount + d * 2, 0, 100);
    else if (k == 2)
        f->tone = (uint8_t)clamp((int32_t)f->tone + d * 2, 0, 100);
    else if (k == 3)
        f->level = (uint8_t)clamp((int32_t)f->level + d * 2, 0, 100);
    else
        return;
    ui.key_turned = 1u;
    ui.zk = (uint8_t)k;                  /* (ZOOM shows it) */
    slx_knob_value(key, k, t);
    app_say(key_knobs(key)[k], t);
    changed();
}
#define KEY_SHOW_MS 160u                 /* a key held this long (or a knob turned) takes the strip: taps don't */

/* the key K1-K4 tune: the white key held, unless a pad was pressed after it */
static int key_tuned(void)
{
    if (ui.key_focus < 0 || !slices_page())
        return -1;
    return ui.pad_focus >= 0 && ui.pad_since > ui.key_since ? -1 : ui.key_focus;
}

static float key_sps(const brk_break_t *b)   /* 16ths in a slice of this break */
{
    return b && b->nslices ? (float)(b->bars * BRK_STEPS_PER_BAR) / (float)b->nslices : 1.0f;
}

/* a length in 16ths as music: 0.5 -> "1/32", 2 -> "1/8", 16 -> "1 BAR", 24 -> "1.5 BAR" */
static void sixteenths_text(float steps, char *t)
{
    static const uint32_t DEN[7] = {2u, 4u, 8u, 16u, 32u, 64u, 128u};
    uint32_t i;
    t[0] = 0;
    if (steps >= 16.0f) {
        tenths_text((int32_t)(steps / 16.0f * 10.0f + 0.5f), t);
        if (t[1] == '.' && t[2] == '0')
            t[1] = 0;                    /* "1.0" -> "1" */
        else if (t[2] == '.' && t[3] == '0')
            t[2] = 0;
        text_cat(t, " BAR");
        return;
    }
    for (i = 0; i < 7u; i++) {           /* the smallest denominator it is a whole number of */
        float n = steps * (float)DEN[i] / 16.0f;
        if (n - (float)(int32_t)(n + 0.001f) < 0.01f && n >= 0.99f) {
            char d[8];
            int_text((int32_t)(n + 0.5f), t);
            text_cat(t, "/");
            int_text((int32_t)DEN[i], d);
            text_cat(t, d);
            return;
        }
    }
    text_cat(t, "1/128");
}

static void key_knob_value(int key, int k, char *t)
{
    const brk_keyset_t *ks = &set.keys[key & 15];
    t[0] = 0;
    if (k == 0)
        sixteenths_text(BRK_KEY_SLICES[ks->len % BRK_KEY_LENS] * key_sps(brk_get_break()), t);
    else if (k == 1) {
        t[0] = ks->pitch > 0 ? '+' : 0;
        t[1] = 0;
        int_text(ks->pitch, t + (ks->pitch > 0));
        text_cat(t, " ST");
    } else if (k == 2)
        pct_text((float)ks->start / 16.0f, t);
    else
        text_cat(t, BRK_KEY_MODE_NAME[ks->mode % BRK_KEY_MODES]);
}

static void key_knob_turn(int key, int k, int32_t d)
{
    brk_keyset_t *ks = &set.keys[key & 15];
    char t[16], n[16];
    if (ui.key_layer) {                  /* the slice's effect layer */
        slx_knob_turn(key, k, d);
        return;
    }
    if (k == 0) {                        /* LENGTH: shortest to longest (3/16 after 1/8, 3/8 after 1/4) */
        int32_t o = 0;
        while (o < (int32_t)BRK_KEY_LENS - 1 && BRK_KEY_ORDER[o] != ks->len)
            o++;
        ks->len = BRK_KEY_ORDER[clamp(o + d, 0, BRK_KEY_LENS - 1)];
    }
    else if (k == 1)
        ks->pitch = (int8_t)clamp((int32_t)ks->pitch + d, -12, 12);
    else if (k == 2)
        ks->start = (uint8_t)clamp((int32_t)ks->start + d, 0, 15);
    else if (k == 3)
        ks->mode = (uint8_t)clamp((int32_t)ks->mode + d, 0, BRK_KEY_MODES - 1);
    else
        return;
    ui.key_turned = 1u;
    ui.zk = (uint8_t)k;                  /* (ZOOM shows it) */
    key_knob_value(key, k, t);
    n[0] = 0;
    text_cat(n, KEY_KNOB[k]);
    app_say(n, t);
    changed();
}

static int key_custom(int key)           /* the key has settings of its own (a dot on its block) */
{
    const brk_keyset_t *ks = &set.keys[key & 15];
    return ks->len != 3u || ks->pitch || ks->start || ks->mode != KEY_LOOP;
}

/* the held key's view: its loop window zoomed to the strip's width, the part this repeat has played lit, the
 * playhead, the slice lines inside it, and a counter of repeats along the bottom */
#define KW_X 4
#define KW_N 232                         /* columns of waveform */
static uint8_t key_px[KW_N];             /* the window's shape (cached: it changes with the key or its settings) */
static uint32_t key_px_sig;

static void key_window(const brk_break_t *b, int key, float *lo, float *w)   /* (as the engine's key_begin) */
{
    const brk_keyset_t *ks = &set.keys[key & 15];
    uint32_t s = (uint32_t)key < b->nslices ? (uint32_t)key : 0u;
    *lo = (float)b->slice[s] + (float)(ks->start & 15u) / 16.0f * (float)(b->slice[s + 1] - b->slice[s]);
    *w = BRK_KEY_SLICES[ks->len % BRK_KEY_LENS] * key_sps(b) * (float)b->len / (float)(b->bars * BRK_STEPS_PER_BAR);
    if (*w < 32.0f)
        *w = 32.0f;
}

/* a grain of the cloud in column c of n (the window's) */
static int key_grain_at(const brk_status_t *st, uint32_t c, uint32_t n)
{
    uint32_t k;
    for (k = 0; k < GRAIN_N; k++)
        if (st->grain[k] && ((uint32_t)st->grain[k] - 1u) * n / 65535u == c)
            return 1;
    return 0;
}

static void draw_key_band(int key, const brk_status_t *st, uint32_t now, int32_t top)
{
    const brk_break_t *b = brk_get_break();
    const brk_keyset_t *ks = &set.keys[key & 15];
    char t[24], v[16];
    float lo, w, ph;
    uint32_t c, sig, len;
    int32_t px = -1, x, live;
    (void)now;
    cv_begin(240, FX_BAND, C_BLACK);
    cv_oy = -top;                        /* (this band's rows of the picture) */
    if (!b || !b->len || !b->pcm) {
        cv_oy = 0;
        cv_blit(0, FX_Y + (uint32_t)top);
        return;
    }
    len = b->len;
    key_window(b, key, &lo, &w);
    sig = (uint32_t)lo ^ (uint32_t)w << 9 ^ len << 3 ^ (uint32_t)key << 27;
    if (sig != key_px_sig) {             /* the window's shape: the peak of each column (wrapping round the end) */
        key_px_sig = sig;
        for (c = 0; c < KW_N; c++) {
            uint32_t i0 = (uint32_t)(lo + w * (float)c / (float)KW_N);
            uint32_t i1 = (uint32_t)(lo + w * (float)(c + 1u) / (float)KW_N);
            uint32_t i, stp = (i1 - i0) / 24u + 1u, pk = 0u;
            for (i = i0; i <= i1; i += stp) {
                int32_t a = b->pcm[i % len];
                uint32_t m = (uint32_t)(a < 0 ? -a : a);
                if (m > pk)
                    pk = m;
            }
            key_px[c] = (uint8_t)(pk * 28u / 32768u);
        }
    }
    live = st->key == key;
    ph = live ? st->key_phase : 0.0f;
    if (live) {                          /* the playhead, while it is inside the window */
        float rel = st->pos - lo;
        if (rel < 0.0f)
            rel += (float)len;
        if (rel >= 0.0f && rel < w)
            px = (int32_t)(rel / w * (float)KW_N);
    }
    /* the title: KEY 5, its length and mode; on the right its pitch */
    t[0] = 0;
    text_cat(t, "KEY ");
    int_text(key + 1, v);
    text_cat(t, v);
    text_cat(t, " ");
    if (ui.key_layer && key_cloud(key)) {   /* the cloud's layer: its sound */
        text_cat(t, "CLOUD");
        x = cv_text(6, 0, &FONT_B, t, C_HI);
        t[0] = 0;
        cloud_knob_value(0, v);
        text_cat(t, v);
        text_cat(t, "  TEXTURE ");
        cloud_knob_value(3, v);
        text_cat(t, v);
        cv_text(x + 8, 4, &FONT_XS, t, C_AMB);
    } else if (ui.key_layer) {           /* the effect layer: the slice's effect */
        const brk_slicefx_t *sf = &set.slx[key & 15];
        text_cat(t, "FX");
        x = cv_text(6, 0, &FONT_B, t, C_HI);
        t[0] = 0;
        text_cat(t, BRK_SLX_NAME[sf->type < BRK_SLX ? sf->type : 0]);
        if (sf->level < 100u) {
            text_cat(t, "  LEVEL ");
            pct_text((float)sf->level * 0.01f, v);
            text_cat(t, v);
        }
        cv_text(x + 8, 4, &FONT_XS, t, sf->type ? C_AMB : C_GRAY);
    } else {
        sixteenths_text(BRK_KEY_SLICES[ks->len % BRK_KEY_LENS] * key_sps(b), v);
        text_cat(t, v);
        x = cv_text(6, 0, &FONT_B, t, C_HI);
        cv_text(x + 8, 4, &FONT_XS, BRK_KEY_MODE_NAME[ks->mode % BRK_KEY_MODES], C_GRAY);
    }
    if (ks->pitch) {
        key_knob_value(key, 1, v);
        cv_text(234 - text_w(&FONT_T, v), 2, &FONT_T, v, C_AMB);
    }
    /* the window: played this repeat lit (from the right when backwards), the rest dim */
    for (c = 0; c < KW_N; c++) {
        int32_t h = key_px[c];
        int lit = live && (st->cloud ? key_grain_at(st, c, KW_N)
                           : (st->key_rev ? (int32_t)c >= px : (int32_t)c <= px) && px >= 0);
        cv_rect(KW_X + (int32_t)c, FX_MID - 4 - h, 1, 2 * h + 1, lit ? C_HI : C_DIM);
    }
    for (c = 1; c <= b->nslices; c++) {  /* the slice lines inside the window */
        float rel = (float)b->slice[c % b->nslices] - lo;
        if (rel <= 0.0f)
            rel += (float)len;
        if (rel > 0.0f && rel < w)
            cv_rect(KW_X + (int32_t)(rel / w * (float)KW_N), 22, 1, 5, C_GRAY);
    }
    if (px >= 0)
        cv_rect(KW_X + px, 20, 2, 70, C_WHITE);
    /* the bottom: this repeat's progress, then a dot for each repeat (sixteen, then round again) */
    cv_rect(KW_X, 88, (int32_t)(ph * 120.0f), 3, live ? C_HI : C_LINE);
    cv_rect(KW_X + (int32_t)(ph * 120.0f), 88, 120 - (int32_t)(ph * 120.0f), 3, C_BLOCK);
    for (c = 0; c < 16u; c++) {
        int on = live && c <= (uint32_t)(st->key_n % 16u);
        cv_rect(132 + (int32_t)c * 7, 86, 5, 6, on ? (c == st->key_n % 16u ? C_WHITE : C_AMB) : C_BLOCK);
    }
    cv_oy = 0;
    cv_blit(0, FX_Y + (uint32_t)top);
}

/* (drawn in two bands of FX_BAND rows: the canvas is 60 rows) */
static void draw_key(int key, const brk_status_t *st, uint32_t now)
{
    draw_key_band(key, st, now, 0);
    draw_key_band(key, st, now, FX_BAND);
}

/* ------------------------------------------------------ a white key held: ZOOM --- */
/* as a pad's (pads.c, PRD A-80): the whole screen in cream amber, SLICE n in big pixels and its length (or, FX
 * flipped, its effect), its loop window in big pixels (38 columns of 6, the part this repeat has played dark, the
 * playhead a bar), the knob turned last with its value and bar, K1-K4 */
#define ZW_N 38
#define ZW_Y 60                          /* the window: 18 cells of 6 from here, its middle at ZW_Y + 54 */
#define Z_MID (ui.rec ? RGB(168, 40, 30) : RGB(200, 140, 66))   /* not played yet */
static uint8_t zw_px[ZW_N];
static uint32_t zw_sig;
static float key_frac(int key, int k)    /* K1-K4's setting along its range (0..1) */
{
    const brk_keyset_t *ks = &set.keys[key & 15];
    const brk_slicefx_t *f = &set.slx[key & 15];
    uint32_t o = 0u;
    if (ui.key_layer && key_cloud(key))
        return (float)*cloud_val(k & 3) * 0.01f;
    if (ui.key_layer)
        return k == 0 ? (float)f->type / (float)(BRK_SLX - 1u) : k == 1 ? (float)f->amount * 0.01f
               : k == 2 ? (float)f->tone * 0.01f : (float)f->level * 0.01f;
    if (k == 0) {
        while (o < BRK_KEY_LENS - 1u && BRK_KEY_ORDER[o] != ks->len)
            o++;
        return (float)o / (float)(BRK_KEY_LENS - 1u);
    }
    return k == 1 ? (float)(ks->pitch + 12) / 24.0f : k == 2 ? (float)ks->start / 15.0f
           : (float)ks->mode / (float)(BRK_KEY_MODES - 1u);
}
static void draw_kzoom(int key, const brk_status_t *st, uint32_t now)
{
    const brk_break_t *b = brk_get_break();
    const brk_keyset_t *ks = &set.keys[key & 15];
    char t[24], r[24], kv[4][16];
    const char *kn[4];
    uint32_t sig = 0u, i, c, len, full = 100 + key != ui.zpad;
    int32_t s, px = -1, live;
    float lo = 0.0f, w = 1.0f;
    (void)now;
    t[0] = r[0] = 0;
    text_cat(t, "SLICE ");
    int_text(key + 1, t + 6);
    if (key_cloud(key))
        text_cat(r, "CLOUD");
    else if (ui.key_layer)
        text_cat(r, set.slx[key & 15].type ? BRK_SLX_NAME[set.slx[key & 15].type % BRK_SLX] : "FX");
    else if (b && b->len)
        sixteenths_text(BRK_KEY_SLICES[ks->len % BRK_KEY_LENS] * key_sps(b), r);
    z_upper(r);
    for (i = 0; r[i]; i++)
        sig = sig * 31u + (uint8_t)r[i];
    sig = z_knobs(kn, kv, sig * 31u + (uint32_t)key);
    if (sig != ui.zsig)
        full = 1u;
    if (b && b->len && b->pcm) {         /* the window's shape: each column's peak, in cells (0..8) */
        uint32_t ws;
        len = b->len;
        key_window(b, key, &lo, &w);
        ws = (uint32_t)lo ^ (uint32_t)w << 9 ^ len << 3 ^ (uint32_t)key << 27;
        if (ws != zw_sig) {
            uint32_t top = 1u, pks[ZW_N];
            zw_sig = ws;
            for (c = 0; c < ZW_N; c++) {
                uint32_t i0 = (uint32_t)(lo + w * (float)c / (float)ZW_N);
                uint32_t i1 = (uint32_t)(lo + w * (float)(c + 1u) / (float)ZW_N), j, stp = (i1 - i0) / 48u + 1u, pk = 0u;
                for (j = i0; j <= i1; j += stp) {
                    int32_t a = b->pcm[j % len];
                    uint32_t m = (uint32_t)(a < 0 ? -a : a);
                    if (m > pk)
                        pk = m;
                }
                pks[c] = pk;
                if (pk > top)
                    top = pk;
            }
            for (c = 0; c < ZW_N; c++)   /* (as tall as the window's loudest: the screen's height) */
                zw_px[c] = (uint8_t)(pks[c] * 17u / (2u * top));
        }
        live = st->key == key;
        if (live) {
            float rel = st->pos - lo;
            if (rel < 0.0f)
                rel += (float)len;
            if (rel >= 0.0f && rel < w)
                px = (int32_t)(rel / w * (float)ZW_N);
        }
    } else
        live = 0;
    for (s = 0; s < 240; s += 60) {
        if (!full && (s == 0 || s == 180))
            continue;
        z_begin(s);
        cv_text(8, 12, &FONT_L, t, Z_INK);
        cv_text(232 - text_w(&FONT_M, r), 16, &FONT_M, r, Z_INK);
        if (b && b->len && b->pcm)
            for (c = 0; c < ZW_N; c++) {
                int32_t h = zw_px[c] < 8u ? zw_px[c] : 8, y, x = 6 + (int32_t)c * Z_K;
                int lit = live && (st->cloud ? key_grain_at(st, c, ZW_N)
                                   : px >= 0 && (st->key_rev ? (int32_t)c >= px : (int32_t)c <= px));
                for (y = 8 - h; y <= 9 + h; y++)
                    cv_rect(x, ZW_Y + y * Z_K, Z_K - 1, Z_K - 1, lit ? Z_INK : Z_MID);
                if ((int32_t)c == px)    /* the playhead */
                    cv_rect(x + 1, ZW_Y, 3, 18 * Z_K + 4, Z_INK);   /* (inside the strips drawn each frame) */
            }
        z_foot(kn, kv, key_frac(key, (int)ui.zk));
        cv_oy = 0;
        cv_blit(0, (uint32_t)s);
    }
    ui.zpad = (int8_t)(100 + key);
    ui.zsig = sig;
}
