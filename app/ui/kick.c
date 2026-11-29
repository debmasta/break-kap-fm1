/* SPDX-License-Identifier: MPL-2.0 */
/* CHOPPAH: the KICK page (EDIT): the kick's layers, effects, macros and output. (Part of app.c's unity: included
 * there in order.) */

/* ---- the KICK page (PRD K-*): EDIT opens it, EDIT again the next sub-page. The white keys are the kick's 16
 * steps, ALGORITHM the layer, PRESETS the built-in kicks, SEL + EDIT through the FX chain or around it */
/* BREAK KAP FM-1 (29 Nov 2026): LOAF BREAKER's kick settings after MACRO: DISTO (its TERROR), DISTO +, SCREAM (its
 * TERROR 2), SYNTH, SYNTH +, LAB, LAB + (its KICK LAB) */
/* (and first, KICK: LOAF BREAKER's eleven kicks to pick from on K1, as its kick menu opens) */
enum { KP_PICK, KP_MIX, KP_LAYER, KP_FX, KP_MACRO, KP_DISTO, KP_DISTO2, KP_SCREAM, KP_SYNTH, KP_SYNTH2, KP_LAB, KP_LAB2,
       KP_OUT, KPAGES };
static const char *const KPAGE_NAME[KPAGES] = {"KICK", "MIX", "LAYER", "LAYER FX", "MACRO", "DISTO", "DISTO +",
                                               "SCREAM", "SYNTH", "SYNTH +", "LAB", "LAB +", "OUT"};
/* the kick's parts in a row, as ALGORITHM turns through them: KICK, MIX, SUB, SUB FX, PUNCH, PUNCH FX, GRIT, GRIT FX,
 * CLICK, CLICK FX, then MACRO .. OUT (each a sub-page, and for a layer its layer) */
#define KP_TAIL0 (2u + 2u * KICK_LAYERS)   /* MACRO's part */
#define KPARTS (KP_TAIL0 + KP_OUT - KP_MACRO + 1u)
static uint32_t kick_part(void)
{
    return ui.kpage <= KP_MIX ? ui.kpage : ui.kpage >= KP_MACRO ? KP_TAIL0 + ui.kpage - KP_MACRO
           : 2u + ui.klayer * 2u + (ui.kpage == KP_FX ? 1u : 0u);
}
static void kick_part_name(uint32_t p, char *t)
{
    if (p <= 1u || p >= KP_TAIL0) {
        text_cat(t, KPAGE_NAME[p <= 1u ? p : KP_MACRO + (p - KP_TAIL0) % (KP_OUT - KP_MACRO + 1u)]);
        return;
    }
    text_cat(t, KICK_LAYER_NAME[(p - 2u) / 2u]);
    if (!((p - 2u) & 1u))
        return;
    text_cat(t, " FX");
}
static void kick_part_set(uint32_t p)
{
    if (p <= 1u)
        ui.kpage = (uint8_t)p;
    else if (p >= KP_TAIL0)
        ui.kpage = (uint8_t)(KP_MACRO + (p - KP_TAIL0) % (KP_OUT - KP_MACRO + 1u));
    else {
        ui.kpage = (p - 2u) & 1u ? KP_FX : KP_LAYER;
        ui.klayer = (uint8_t)((p - 2u) / 2u);
    }
    page_say();
}
static uint32_t kx_len0(const char *t)
{
    uint32_t n = 0u;
    while (t[n])
        n++;
    return n;
}
static const char *kick_pre_name(void)   /* the kick the kick playing began as (its LAB's pre: a built-in, or KICK
                                          * 12-20's own, app.c KVAR) */
{
    uint32_t p = set.klab.pre ? set.klab.pre - 1u : KICK_PRESET_ROTTERDAM;
    return p < KICK_PRESETS ? KICK_PRESET_NAME[p] : KVAR[(p - KICK_PRESETS) % (KICK_MEMS - KICK_PRESETS_ON)].name;
}
static void kick_slot_text(char *t)      /* "7 TERROR" */
{
    int_text((int32_t)set.kslot % (int32_t)KICK_MEMS + 1, t + kx_len0(t));
    text_cat(t, " ");
    text_cat(t, kick_pre_name());
}
static void kick_slot(int32_t d)         /* K1 on KICK: KICK 1-20, the next or the one before; the pattern playing keeps it */
{
    char t[24];
    kmem_go((set.kslot + (d > 0 ? 1u : KICK_MEMS - 1u)) % KICK_MEMS);
    set.pat_kick[set.pattern % 16u] = (uint8_t)(set.kslot + 1u);
    t[0] = 0;
    kick_slot_text(t);
    app_say("KICK", t);
    ui.redraw |= RG_BLOCKS | RG_FOOT;
    changed();
}
static uint32_t kick_pick_pos(void)      /* the built-in kick playing: its place in LOAF BREAKER's round (its LAB's
                                          * pre, kept with the settings; none: ROTTERDAM, the kick to start) */
{
    uint32_t p = set.klab.pre ? set.klab.pre - 1u : KICK_PRESET_ROTTERDAM, j;
    for (j = 0; j < KICK_PRESETS_ON; j++)
        if (KICK_PRESET_ORD[j] == p)
            return j;
    return 0u;
}
static void kick_pick(int32_t d)         /* PRESETS on the kick's pages: KICK n's sound the next built-in, or the one
                                          * before (its SYNTH, LAB) */
{
    uint32_t pos = (kick_pick_pos() + (d > 0 ? 1u : KICK_PRESETS_ON - 1u)) % KICK_PRESETS_ON, p = KICK_PRESET_ORD[pos];
    ui.kpreset = (uint8_t)pos;
    kick_preset(&set.kick, p);
    kick_extra(p);
    set.klab.pre = (uint8_t)(p + 1u);
    app_say("KICK", KICK_PRESET_NAME[p]);
    ui.redraw |= RG_BLOCKS | RG_FOOT;
    changed();
}
static const char *const KN_KICK[KPAGES][4] = {{"KICK", "DISTO", "DRIVE", "VOLUME"},
                                               {"SUB", "PUNCH", "GRIT", "CLICK"},
                                               {"LEVEL", "PITCH", "DECAY", "TONE"},
                                               {"EFFECT", "", "", "WET"},
                                               {"SUB", "PUNCH", "GRIT", "INTENSITY"},
                                               {"AMOUNT", "TYPE", "DRIVE", "SCREECH"},
                                               {"SUB", "FIZZ", "SUSTAIN", "TAIL"},
                                               {"AMOUNT", "SUB", "SCREAM", "PUSH"},
                                               {"DROP", "TIME", "SHAPE", "HOLD"},
                                               {"RUMBLE", "LENGTH", "ASYM", "TUNE"},
                                               {"TAIL", "NOTE", "END", "DRIVE"},
                                               {"CURVE", "FILTER", "F TIME", "AMOUNT"},
                                               {"VOLUME", "", "", ""}};
/* LOAF BREAKER's settings on those pages: where each lives, its range (-50..50 signed, 0..n) */
static const char *const KT_TYPE_NAME[KICK_T_TYPES] = {"FOLD", "CLIP", "CRUSH", "RECT", "TUBE", "HALF", "SINE",
                                                      "WRAP", "FUZZ"};
static const char *const KTM_NAME[KTM_N] = {"CLASSIC", "CLEAN", "SPLIT", "DIRTY", "CHOP"};
static const char *const KCURVE_NAME[3] = {"EXP", "LINEAR", "SNAP"};
static uint8_t *kx_byte(int i, int32_t *lo, int32_t *hi)   /* the page's knob i: its byte, its range */
{
    kick_t *k = &set.kick;
    kick_lab_t *l = &set.klab;
    static const uint8_t SYN[2][4] = {{KS_DROP, KS_TIME, KS_SHAPE, KS_HOLD}, {KS_RUMBLE, KS_RTIME, KS_ASYM, KS_TUNE}};
    *lo = -50;
    *hi = 50;
    switch (ui.kpage) {
    case KP_DISTO:
        *lo = 0;
        *hi = i == 1 ? (int32_t)KICK_T_TYPES - 1 : 100;
        if (i == 2) {
            *lo = -50;
            *hi = 50;
        }
        return i == 0 ? &KICK_TERROR(k) : i == 1 ? &KICK_T_TYPE(k) : i == 2 ? &KICK_T_DRIVE(k) : &KICK_T_SCREECH(k);
    case KP_DISTO2:
        return i == 0 ? &KICK_T_SUB(k) : i == 1 ? &KICK_T_FIZZ(k) : i == 2 ? &KICK_T_SUS(k) : &KICK_T_TAIL(k);
    case KP_SCREAM:
        if (i == 0) {
            *lo = 0;
            *hi = 100;
        }
        return i == 0 ? &KICK_TERROR2(k) : i == 1 ? &KICK_T2_SUB(k) : i == 2 ? &KICK_T2_SCREAM(k) : &KICK_T2_PUSH(k);
    case KP_SYNTH:
    case KP_SYNTH2:
        return (uint8_t *)&set.ksyn[SYN[ui.kpage - KP_SYNTH][i & 3]];
    case KP_LAB:
        *lo = 0;
        *hi = i == 0 ? KTM_N - 1 : i == 1 ? 24 : i == 2 ? (int32_t)KICK_END_MAX : 100;
        return i == 0 ? &l->mode : i == 1 ? &l->note : i == 2 ? &l->end : &l->drive;
    default:                             /* LAB + */
        *lo = 0;
        *hi = i == 0 ? 2 : 100;
        return i == 0 ? &l->curve : i == 1 ? &l->filt : i == 2 ? &l->ftime : &l->amt;
    }
}
static uint32_t kx_len(const char *t)
{
    uint32_t n = 0u;
    while (t[n])
        n++;
    return n;
}
static int32_t kx_get(int i)             /* its value (signed where the range is) */
{
    int32_t lo, hi;
    uint8_t *b = kx_byte(i, &lo, &hi);
    return lo < 0 ? (int32_t)(int8_t)*b : (int32_t)*b;
}
static void kx_text(int i, char *t)
{
    int32_t v = kx_get(i);
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (ui.kpage == KP_DISTO && i == 1)
        text_cat(t, KT_TYPE_NAME[(uint32_t)v % KICK_T_TYPES]);
    else if (ui.kpage == KP_LAB && i == 0)
        text_cat(t, KTM_NAME[(uint32_t)v % KTM_N]);
    else if (ui.kpage == KP_LAB && i == 1) {
        if (!v)
            text_cat(t, "FREE");
        else {                           /* MIDI 22 + n: A#0 .. A2 */
            text_cat(t, NN[(uint32_t)(22 + v) % 12u]);
            int_text((22 + v) / 12 - 1, t + kx_len(t));
        }
    } else if (ui.kpage == KP_LAB && i == 2) {
        if (!v)
            text_cat(t, "OFF");
        else {
            int_text((int32_t)(kick_lab_ms(KLM_END, (uint32_t)v) + 0.5f), t);
            text_cat(t, " MS");
        }
    } else if (ui.kpage == KP_LAB2 && i == 0)
        text_cat(t, KCURVE_NAME[(uint32_t)v % 3u]);
    else if ((ui.kpage == KP_DISTO || ui.kpage == KP_SCREAM) && i == 0 && !v)
        text_cat(t, "OFF");
    else {
        int32_t lo, hi;
        (void)kx_byte(i, &lo, &hi);
        if (lo < 0 && v > 0)
            text_cat(t, "+");
        int_text(v, t + kx_len(t));
    }
}
static const char *const KFX_PARAM[KICK_FX][2] = {{"", ""}, {"GAIN", "TONE"}, {"BITS", "RATE"},
                                                  {"CUTOFF", "RESO"}, {"FREQ", ""}};
/* the macros: each moves a few of the sound's settings together */
#define KM_N 3u
static float *kick_macro(int m, uint32_t j)
{
    kick_t *k = &set.kick;
    switch (m) {
    case 0:                              /* SUB: its level, its tail, its weight */
        return j == 0u ? &k->l[KL_SUB].level : j == 1u ? &k->l[KL_SUB].decay : &k->l[KL_SUB].tone;
    case 1:                              /* PUNCH: its level, its sweep, the click */
        return j == 0u ? &k->l[KL_PUNCH].level : j == 1u ? &k->l[KL_PUNCH].tone : &k->l[KL_CLICK].level;
    default:                             /* GRIT: its level, its dirt, its tail */
        return j == 0u ? &k->l[KL_GRIT].level : j == 1u ? &k->l[KL_GRIT].tone : &k->l[KL_GRIT].decay;
    }
}
static float kick_macro_value(int m)
{
    uint32_t j;
    float v = 0.0f;
    for (j = 0; j < KM_N; j++)
        v += *kick_macro(m, j);
    return v * (1.0f / (float)KM_N);
}
static const char *kick_knob_name(int i)
{
    if (ui.kpage == KP_FX && (i == 1 || i == 2))
        return KFX_PARAM[set.kick.l[ui.klayer % KICK_LAYERS].fx % KICK_FX][i - 1];
    return KN_KICK[ui.kpage % KPAGES][i];
}
static void kick_value(int i, char *t)
{
    const kick_t *k = &set.kick;
    const kick_layer_t *l = &k->l[ui.klayer % KICK_LAYERS];
    t[0] = 0;
    switch (ui.kpage) {
    case KP_PICK:
        if (i == 0)                      /* (the foot's: its number; the name is big above) */
            int_text((int32_t)set.kslot % (int32_t)KICK_MEMS + 1, t);
        else if (i == 1) {
            if (KICK_TERROR(k))
                int_text(KICK_TERROR(k), t);
            else
                text_cat(t, "OFF");
        } else
            pct_text(i == 2 ? k->intensity : k->volume, t);
        break;
    case KP_MIX:
        pct_text(k->l[i].level, t);
        break;
    case KP_LAYER:
        if (i == 1)
            hz_text(kick_pitch_hz(ui.klayer, l->pitch), t);
        else if (i == 2) {
            int_text((int32_t)(kick_decay_ms(ui.klayer, l->decay) + 0.5f), t);
            text_cat(t, " MS");
        } else
            pct_text(i == 0 ? l->level : l->tone, t);
        break;
    case KP_FX:
        if (i == 0)
            text_cat(t, KICK_FX_NAME[l->fx % KICK_FX]);
        else if (i == 3)
            pct_text(l->wet, t);
        else if (!kick_knob_name(i)[0])
            ;
        else if (l->fx == KFX_CRUNCH && i == 1) {
            int_text((int32_t)kick_fx_bits(l->fa), t);
            text_cat(t, " BIT");
        } else if ((l->fx == KFX_FILTER || l->fx == KFX_RING) && i == 1)
            hz_text(kick_fx_hz(l->fx, l->fa), t);
        else
            pct_text(i == 1 ? l->fa : l->fb, t);
        break;
    case KP_MACRO:
        pct_text(i == 3 ? k->intensity : kick_macro_value(i), t);
        break;
    case KP_OUT:
        if (i == 0)
            pct_text(k->volume, t);
        break;
    default:
        kx_text(i, t);
        break;
    }
}
static void kick_knob_turn(int i, int32_t d)
{
    kick_t *k = &set.kick;
    kick_layer_t *l = &k->l[ui.klayer % KICK_LAYERS];
    char t[16];
    switch (ui.kpage) {
    case KP_PICK:
        if (i == 0) {
            kick_slot(d);
            return;
        }
        if (i == 1)
            KICK_TERROR(k) = (uint8_t)clamp((int32_t)KICK_TERROR(k) + d, 0, 100);
        else if (i == 2)
            k->intensity = knob_f(k->intensity, d, 0.02f, 0.0f, 1.0f);
        else
            k->volume = knob_f(k->volume, d, 0.02f, 0.0f, 1.0f);
        break;
    case KP_MIX:
        k->l[i].level = knob_f(k->l[i].level, d, 0.02f, 0.0f, 1.0f);
        break;
    case KP_LAYER: {
        float *p = i == 0 ? &l->level : i == 1 ? &l->pitch : i == 2 ? &l->decay : &l->tone;
        *p = knob_f(*p, d, i == 1 ? 0.01f : 0.02f, 0.0f, 1.0f);
        break;
    }
    case KP_FX:
        if (i == 0)
            l->fx = (uint8_t)clamp((int32_t)l->fx + (d > 0 ? 1 : -1), 0, KICK_FX - 1);
        else if (i == 3)
            l->wet = knob_f(l->wet, d, 0.02f, 0.0f, 1.0f);
        else if (kick_knob_name(i)[0]) {
            float *p = i == 1 ? &l->fa : &l->fb;
            *p = knob_f(*p, d, 0.02f, 0.0f, 1.0f);
        }
        break;
    case KP_MACRO:
        if (i == 3)
            k->intensity = knob_f(k->intensity, d, 0.02f, 0.0f, 1.0f);
        else {
            uint32_t j;
            for (j = 0; j < KM_N; j++)
                *kick_macro(i, j) = knob_f(*kick_macro(i, j), d, 0.02f, 0.0f, 1.0f);
        }
        break;
    case KP_OUT:
        if (i == 0)
            k->volume = knob_f(k->volume, d, 0.02f, 0.0f, 1.0f);
        else
            return;
        break;
    default: {                           /* LOAF BREAKER's: a step a detent (fast turns, more) */
        int32_t lo, hi, v = kx_get(i), s = d > 2 || d < -2 ? d * 2 : d;
        uint8_t *b = kx_byte(i, &lo, &hi);
        v = clamp(v + s, lo, hi);
        *b = (uint8_t)(int8_t)v;
        break;
    }
    }
    kick_value(i, t);
    if (ui.kpage == KP_LAYER || (ui.kpage == KP_FX && i)) {   /* "GRIT  DECAY 240 MS" */
        char w[24];
        w[0] = 0;
        text_cat(w, kick_knob_name(i));
        text_cat(w, " ");
        text_cat(w, t);
        app_say(KICK_LAYER_NAME[ui.klayer % KICK_LAYERS], w);
    } else
        app_say(kick_knob_name(i), t);
    ui.redraw |= RG_BLOCKS;
    changed();
}

/* the KICK page's strip: the kick's shape and its layers' levels; then its 16 steps (the one playing outlined),
 * what the page edits and where the kick goes */

/* EDIT's lower strip: the three drums side by side, each its own waveform (one hit, worked out again when its sound
 * changes), the one edited outlined, lit on its hits */
#define DW 48u                           /* a drum's waveform: its columns (four drums: KICK SNARE HAT CLAP) */
static uint8_t drum_px[NLANES][DW];
static uint32_t drum_sig[NLANES] = {1u, 1u, 1u, 1u};
static uint32_t sig_of(const void *p, uint32_t n)
{
    uint32_t i, h = 2166136261u;
    for (i = 0; i < n; i++)
        h = (h ^ ((const uint8_t *)p)[i]) * 16777619u;
    return h;
}
static void draw_drums(const brk_status_t *st)
{
    uint32_t i, c;
    for (i = 0; i < NLANES; i++) {
        uint32_t sig = i ? sig_of(pv_of(i - 1u), sizeof set.perc.v[0]) : sig_of(&set.kick, sizeof set.kick) ^
                                            sig_of(set.ksyn, KS_N) * 3u ^ sig_of(&set.klab, sizeof set.klab) * 7u;
        if (sig != drum_sig[i]) {        /* its hit again, over a window that fits its decay, as tall as the box */
            uint32_t pk = 0u;
            drum_sig[i] = sig;
            if (i) {
                float d = perc_decay_ms(i - 1u, pv_of(i - 1u)->decay) * 1.4f;
                perc_shape(i - 1u, pv_of(i - 1u), drum_px[i], DW, (uint32_t)brk_clampf(d, 60.0f, 900.0f), 120u);
            } else
                kick_shape(&set.kick, drum_px[0], DW, 600u, 120u);
            for (c = 0; c < DW; c++)
                pk = drum_px[i][c] > pk ? drum_px[i][c] : pk;
            for (c = 0; c < DW && pk; c++)
                drum_px[i][c] = (uint8_t)(drum_px[i][c] * 30u / pk);
        }
    }
    cv_begin(240, 52, C_BLACK);
    for (i = 0; i < NLANES; i++) {
        int32_t x = 2 + (int32_t)i * 60;
        int sel = i == ui.einst, hit = st->playing && st->bar16 >= 0 && (lane_now[i] >> st->bar16 & 1u);
        uint16_t ink = hit ? C_BLACK : sel ? C_HI : C_GRAY;
        cv_rect(x, 2, 56, 48, sel ? C_WHITE : C_LINE);
        cv_rect(x + 1, 3, 54, 46, hit ? C_BLOCK_HI : C_BLACK);
        cv_text(x + 4, 4, &FONT_T, LANE_NAME[i], hit ? C_BLACK : sel ? C_HI : C_GRAY);   /* (seq.c: KICK SNARE HAT CLAP) */
        cv_rect(x + 4, 33, DW, 1, hit ? C_BLACK : C_LINE);   /* the centre line, the hit mirrored about it */
        for (c = 0; c < DW; c++)
            if (drum_px[i][c])
                cv_rect(x + 4 + (int32_t)c, 33 - drum_px[i][c] / 2, 1, drum_px[i][c] | 1, ink);
    }
    cv_blit(0, 140);
}

/* the kick's page (EDIT): as the snare's and the hat's: its part's four settings as bars (lit), and under them the
 * four layers' levels (the one the part edits lit, amber with an effect on); then the three drums */
static float kick_knob_f(int i)          /* the part's knob i, 0..1 (as its bar) */
{
    const kick_t *k = &set.kick;
    const kick_layer_t *l = &k->l[ui.klayer % KICK_LAYERS];
    switch (ui.kpage) {
    case KP_PICK:
        return i == 0 ? (float)set.kslot / (float)(KICK_MEMS - 1u) : i == 1 ? (float)KICK_TERROR(k) * 0.01f
               : i == 2 ? k->intensity : k->volume;
    case KP_MIX:
        return k->l[i].level;
    case KP_LAYER:
        return i == 0 ? l->level : i == 1 ? l->pitch : i == 2 ? l->decay : l->tone;
    case KP_FX:
        return i == 0 ? (float)l->fx / (float)(KICK_FX - 1) : i == 1 ? l->fa : i == 2 ? l->fb : l->wet;
    case KP_MACRO:
        return i == 3 ? k->intensity : kick_macro_value(i);
    case KP_OUT:
        return i == 0 ? k->volume : 0.0f;
    default: {
        int32_t lo, hi;
        (void)kx_byte(i, &lo, &hi);
        return (float)(kx_get(i) - lo) / (float)(hi - lo);
    }
    }
}
static void draw_kick(const brk_status_t *st)
{
    const kick_t *k = &set.kick;
    uint32_t i;
    char t[24];
    cv_begin(240, 52, C_BLACK);
    t[0] = 0;
    text_cat(t, "KICK  ");
    kick_part_name(kick_part(), t);
    cv_text(6, 0, &FONT_XS, t, C_GRAY);
    if (ui.kpage == KP_PICK) {           /* KICK: the kick playing, big, its knobs under it */
        char v[28];
        v[0] = 0;
        text_cat(v, "KICK ");
        kick_slot_text(v);
        cv_text(6, 14, text_w(&FONT_L, v) <= 228 ? &FONT_L : text_w(&FONT_M, v) <= 228 ? &FONT_M : &FONT_B, v,
                C_HI);                   /* (MILLENNIUM: smaller) */
        for (i = 1; i < 4u; i++) {
            v[0] = 0;
            kick_value((int)i, v);
            t[0] = 0;
            text_cat(t, KN_KICK[KP_PICK][i]);
            text_cat(t, " ");
            text_cat(t, v);
            cv_text(6 + (int32_t)(i - 1u) * 78, 38, &FONT_XS, t, C_GRAY);
        }
        cv_blit(0, 88);
        draw_drums(st);
        return;
    }
    for (i = 0; i < 4u; i++) {           /* the part's four settings */
        int32_t x = 6 + (int32_t)i * 58;
        const char *n = kick_knob_name((int)i);
        if (!n[0])
            continue;
        cv_text(x, 16, &FONT_XS, n, C_GRAY);
        cv_rect(x, 29, 52, 3, C_BLOCK);
        cv_rect(x, 29, (int32_t)(52.0f * brk_clampf(kick_knob_f((int)i), 0.0f, 1.0f) + 0.5f), 3, C_HI);
    }
    for (i = 0; i < KICK_LAYERS; i++) {  /* the layers' levels */
        int32_t x = 6 + (int32_t)i * 58;
        int lit = i == ui.klayer && (ui.kpage == KP_LAYER || ui.kpage == KP_FX);   /* (MIX: the row above is them) */
        cv_text(x, 34, &FONT_XS, KICK_LAYER_NAME[i], lit ? C_GRAY : C_DIM);
        cv_rect(x, 47, 52, 3, C_BLOCK);
        cv_rect(x, 47, (int32_t)(52.0f * k->l[i].level + 0.5f), 3, lit ? C_HI : k->l[i].fx ? C_AMB : C_DIM);
    }
    cv_blit(0, 88);
    draw_drums(st);
}
