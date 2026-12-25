/* SPDX-License-Identifier: MPL-2.0 */
/* CHOPPAH: the pattern sequencer (SEQ), the drum lanes and REC. (Part of app.c's unity: included there in order.) */

/* ---- the pattern sequencer (SEQ) and the drum lanes: the white keys on the SEQ, KICK and SNARE / HAT pages, REC */
enum { SL_BREAK1, SL_BREAK2, SL_KICK, SL_SNARE, SL_HAT, SL_CLAP, NSEQL };
static const char *const SEQ_LANE_NAME[NSEQL] = {"STEPS 1-16", "STEPS 17-32", "KICK", "SNARE", "HAT", "CLAP"};
static const char *const LANE_NAME[NLANES] = {"KICK", "SNARE", "HAT", "CLAP"};
#define NDRUMV 3u                        /* the drums' own voices: SNARE, HAT, CLAP (LOAF BREAKER's) */
static perc_voice_t *pv_of(uint32_t v) { return v % NDRUMV < 2u ? &set.perc.v[v % NDRUMV] : &set.clap; }
static void seq_value(int i, char *t);
enum { UNDO_RANDOM = 1, UNDO_CLEAR, UNDO_COPY, UNDO_LANE };   /* (UNDO_LANE + the knob) */
static void undo_mark(uint32_t what);
static uint32_t n_slices(void)
{
    const brk_break_t *b = brk_get_break();
    return b && b->nslices < 16u ? b->nslices : 16u;
}
static pat_t *pat_now(void) { return &pats.p[set.pattern % NPAT]; }
static int hat_open(uint32_t i) { return pat_now()->st[i & 15u][2] >> 6 & 1u; }
static void hat_open_set(uint32_t i, int on)
{
    uint8_t *b = &pat_now()->st[i & 15u][2];
    *b = (uint8_t)(on ? *b | 0x40u : *b & ~0x40u);
}

/* undo: a copy of the pattern taken before a change that wipes (SEL + ARP, SEL + REC, the drum lanes' FILL, CLEAR /
 * 4X4, COPY); a burst of the same change within 1.5 s is one. SEL + SAVE swaps it back in, and again swaps it out (redo) */
static pat_t undo_pat;
static uint32_t undo_pev[BRK_PEV_N] PLAT_POOL;   /* (and its pads as REC played them) */
static uint8_t undo_pev_n;
static uint8_t undo_idx = 0xFFu, undo_what;
static uint32_t undo_t;
static brk_fxslot_t undo_psn[NPFX] PLAT_POOL;   /* (and its ARP keys, BREAK KAP FM-1) */
static uint8_t undo_psn_has;
static void undo_mark_at(uint32_t p, uint32_t what)   /* pattern p, before what (UNDO_*); a burst of the same one is one */
{
    uint32_t now = plat_ms();
    p %= NPAT;
    if (undo_idx != p || what != undo_what || now - undo_t > 1500u) {
        uint32_t k;
        undo_what = (uint8_t)what;
        undo_pat = pats.p[p];
        for (k = 0; k < NPFX; k++)
            undo_psn[k] = psn.s[p][k];
        undo_psn_has = psn.has[p];
        undo_pev_n = pevs.n[p];
        for (k = 0; k < BRK_PEV_N; k++)
            undo_pev[k] = pevs.iv[p][k];
        undo_idx = (uint8_t)p;
    }
    undo_t = now;
}
static void undo_mark(uint32_t what)     /* what: which change (UNDO_*), on the pattern playing */
{
    undo_mark_at(set.pattern, what);
}
static void undo_swap(void)
{
    pat_t t;
    char n[6] = "P";
    if (undo_idx >= NPAT) {
        app_warn("UNDO", "NOTHING YET");
        return;
    }
    t = pats.p[undo_idx];
    pats.p[undo_idx] = undo_pat;
    undo_pat = t;
    {
        uint32_t k, w;
        uint8_t m = pevs.n[undo_idx];
        pevs.n[undo_idx] = undo_pev_n;
        undo_pev_n = m;
        for (k = 0; k < BRK_PEV_N; k++) {
            w = pevs.iv[undo_idx][k];
            pevs.iv[undo_idx][k] = undo_pev[k];
            undo_pev[k] = w;
        }
        for (k = 0; undo_what == UNDO_COPY && k < NPFX; k++) {   /* (a copy: the next one's ARP keys too; the
                                                                     * others leave the keys as they are now) */
            brk_fxslot_t s = psn.s[undo_idx][k];
            psn.s[undo_idx][k] = undo_psn[k];
            undo_psn[k] = s;
        }
        if (undo_what == UNDO_COPY) {
            m = psn.has[undo_idx];
            psn.has[undo_idx] = undo_psn_has;
            undo_psn_has = m;
        }
    }
    undo_t = 0u;                         /* (the next change takes a fresh copy) */
    if (undo_idx == set.pattern % NPAT) {
        if (undo_what == UNDO_COPY)
            psn_apply(set.pattern);
        pat_apply();
    }
    set_dirty = 1u;
    int_text((int32_t)undo_idx + 1, n + 1);
    app_say("UNDO", n);
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static uint32_t pat_len(void)            /* the steps the engine plays of a pattern: the break's (2 bars: 32) */
{
    const brk_break_t *b = brk_get_break();
    uint32_t n = (b ? b->bars : 2u) * BRK_STEPS_PER_BAR;
    return n < PAT_STEPS ? n : PAT_STEPS;
}
static void lane_toggle(uint32_t l, uint32_t i)   /* (the hat: off, closed, open, off: LOAF BREAKER's OH) */
{
    pat_t *p = pat_now();
    if (l == LANE_HAT && p->lane[l] >> i & 1u && !hat_open(i))
        hat_open_set(i, 1);
    else {
        p->lane[l] ^= (uint16_t)(1u << i);
        if (l == LANE_HAT)
            hat_open_set(i, 0);
    }
    pat_lanes_out();
    say_int(p->lane[l] >> i & 1u ? (l == LANE_HAT && hat_open(i) ? "OPEN HAT" : LANE_NAME[l]) : "OFF", (int32_t)i + 1, "");
    ui.redraw |= RG_BLOCKS | RG_FOOT;
    set_dirty = 1u;
}
/* REC: the step a key or a note lands on (the one playing, or the next past its middle) */
static uint32_t rec_at(uint32_t len, int bar)
{
    brk_status_t st;
    int32_t k;
    brk_status(&st);
    k = bar ? st.bar16 : st.step;
    if (k < 0)
        k = 0;
    return ((uint32_t)k + (st.phase > 0.5f ? 1u : 0u)) % len;
}
/* REC (BREAK KAP FM-1): the black keys held while it plays are added on each step they are held over, layer on
 * layer (REC stays on: the pattern plays what it holds while the next is added); a black key pressed with SEL held
 * erases its pad from the steps it is held over instead (it doesn't sound). SEL + REC clears them with the rest */
static void rec_pads(uint32_t add, uint32_t erase)
{
    uint32_t k = rec_at(pat_len(), 0), m, n;
    uint8_t *b = pat_now()->st[k];
    m = step_pads(b);
    n = (m | add) & ~erase;
    if (n == m)
        return;
    step_pads_put(b, n);
    pat_step_out(k);
    set_dirty = 1u;
}
/* REC's pads as played (BREAK KAP FM-1, PRD A-86): a black key held while REC records is written as it was played, when it was
 * pressed and for how long, in 16ths of a step (brk_padev), not on whole steps; layer on layer (the same pad's pieces join),
 * SEL + the key erases that much of it. pev_put: the pad's pieces as a mask of the pattern's ticks, the piece added or taken
 * away, the pieces again */
/* (ids: 0..10 the pads, 16..26 the ARP page's effects as played, 20 Dec 2026: on any page, held or latched) */
#define PEV_IDS (PEV_ARP + NPFX)
#define PEV_ID_OK(i) ((i) < BRK_NPADS || ((i) >= PEV_ARP && (i) < PEV_IDS))
static uint16_t pev_t0[PEV_IDS] PLAT_POOL, pev_acc[PEV_IDS] PLAT_POOL;
static uint32_t pev_held, pev_er;
static uint16_t pev_last;
static int pev_tick(uint32_t *T)         /* where the pattern is, in 16ths of a step (-1: not begun) */
{
    brk_status_t st;
    uint32_t len = pat_len();
    brk_status(&st);
    *T = len * 16u;
    if (st.step < 0 || !len)
        return -1;
    return (int)((((uint32_t)st.step % len) * 16u + (uint32_t)(brk_clampf(st.phase, 0.0f, 0.999f) * 16.0f)) % *T);
}
static void pev_put(uint32_t pad, uint32_t s, uint32_t len, int erase, uint32_t T)
{
    uint32_t bm[(PAT_STEPS * 16u + 31u) / 32u], keep[BRK_PEV_N], nk = 0u, i, k, z, run, p = set.pattern % NPAT, n = pevs.n[p], full = 0u;
    if (!T || T > PAT_STEPS * 16u)
        return;
    for (i = 0; i < (T + 31u) / 32u; i++)
        bm[i] = 0u;
    for (i = 0; i < n; i++) {            /* (the others kept; this pad's pieces onto the mask) */
        uint32_t w = pevs.iv[p][i], ws = (w & 511u) % T, wl = w >> 9 & 1023u;
        if ((w >> 19 & 31u) != pad) {
            keep[nk++] = w;
            continue;
        }
        if (wl > T)
            wl = T;
        for (k = 0; k < wl; k++)
            bm[(ws + k) % T / 32u] |= 1u << ((ws + k) % T % 32u);
    }
    if (len > T)
        len = T;
    for (k = 0; k < len; k++) {
        uint32_t t = (s + k) % T;
        if (erase)
            bm[t / 32u] &= ~(1u << (t % 32u));
        else
            bm[t / 32u] |= 1u << (t % 32u);
    }
    for (z = 0; z < T && (bm[z / 32u] >> (z % 32u) & 1u); z++)
        ;
    if (z == T) {                        /* (the whole pattern) */
        if (nk < BRK_PEV_N)
            keep[nk++] = BRK_PEV(0u, T, pad);
    } else
        for (k = 1, run = 0; k <= T; k++) {   /* (from the first gap round: a piece over the end stays one) */
            uint32_t t = (z + k) % T, on = k < T ? bm[t / 32u] >> (t % 32u) & 1u : 0u;
            if (on)
                run++;
            else if (run) {
                if (nk < BRK_PEV_N)
                    keep[nk++] = BRK_PEV((t + T - run) % T, run, pad);
                else
                    full = 1u;
                run = 0u;
            }
        }
    for (i = 0; i < nk; i++)
        pevs.iv[p][i] = keep[i];
    pevs.n[p] = (uint8_t)nk;
    if (full)
        app_warn("REC", "FULL");
    set_dirty = 1u;
}
static void rec_pev(uint32_t held, uint32_t erase)
{
    uint32_t T, i, d;
    int t = pev_tick(&T);
    if (t < 0)
        return;
    d = pev_held ? ((uint32_t)t + T - pev_last) % T : 0u;
    for (i = 0; i < PEV_IDS; i++) {
        uint32_t on = held >> i & 1u, was = pev_held >> i & 1u;
        if (!PEV_ID_OK(i))
            continue;
        if (on && !was) {                /* pressed: from here */
            pev_t0[i] = (uint16_t)t;
            pev_acc[i] = 0u;
            pev_er = (pev_er & ~(1u << i)) | (erase >> i & 1u) << i;
        } else if (was) {
            uint32_t a = pev_acc[i] + d;
            pev_acc[i] = (uint16_t)(a > 0xFFFFu ? 0xFFFFu : a);
            if (!on)                     /* let go: that long */
                pev_put(i, pev_t0[i], pev_acc[i] ? pev_acc[i] : 1u, (int)(pev_er >> i & 1u), T);
        }
    }
    pev_held = held;
    pev_last = (uint16_t)t;
}
static void rec_pev_end(void)            /* REC off, or stopped, with keys still held: they end there */
{
    uint32_t T, i;
    if (!pev_held)
        return;
    (void)pev_tick(&T);
    for (i = 0; i < PEV_IDS; i++)
        if (pev_held >> i & 1u && PEV_ID_OK(i))
            pev_put(i, pev_t0[i], pev_acc[i] ? pev_acc[i] : 1u, (int)(pev_er >> i & 1u), T);
    pev_held = 0u;
}
static uint32_t pev_arp(uint32_t ahead)  /* the ARP effects REC wrote, on now or within `ahead` 16ths of a step (bit i:
                                          * black key i); the render itself plays them (brk_padev_ids) */
{
    uint32_t T, i, m = 0u, p = set.pattern % NPAT, n = pevs.n[p];
    int t = pev_tick(&T);
    if (t < 0 || !T)
        return 0u;
    for (i = 0; i < n; i++) {
        uint32_t w = pevs.iv[p][i], id = w >> 19 & 31u, s = w & 511u, len = w >> 9 & 1023u;
        if (id >= PEV_ARP && id < PEV_IDS && (len + ahead >= T || ((uint32_t)t + ahead + T - s) % T < len + ahead))
            m |= 1u << (id - PEV_ARP);
    }
    return m;
}
/* REC writes a white key as the key (PRD A-88): its step plays the key with its settings (pitch, length, start, mode, CLOUD), and
 * the steps it was held over hold it on; let go, the next step plays again. rk: the key being written, held */
static int8_t rk_slice = -1;
static uint8_t rk_last;
static uint32_t rk_midi;                 /* (the MIDI notes 48..63 held) */
static void rec_slice(uint32_t s)
{
    uint32_t k = rec_at(pat_len(), 0);
    pat_now()->st[k][0] = (uint8_t)(s + 2u);
    pat_now()->st[k][1] = 0x40u;
    pat_step_out(k);
    rk_slice = (int8_t)s;
    rk_last = (uint8_t)k;
    set_dirty = 1u;
}
static void rec_key_hold(void)           /* each frame while REC records: the key still held, on the steps it reaches */
{
    brk_status_t st;
    uint32_t len = pat_len(), cur, j, s;
    if (rk_slice < 0)
        return;
    s = (uint32_t)rk_slice;
    if (!(ui.keys >> WK[s & 15u] & 1u) && !(rk_midi >> s & 1u)) {
        rk_slice = -1;
        return;
    }
    brk_status(&st);
    if (st.step < 0 || !len)
        return;
    cur = (uint32_t)st.step % len;
    if ((cur + len - rk_last) % len == 0u || (cur + len - rk_last) % len > len / 2u)
        return;                          /* (not on yet: the press was rounded to the next step) */
    for (j = (rk_last + 1u) % len;; j = (j + 1u) % len) {
        pat_now()->st[j][0] = (uint8_t)(s + 2u);
        pat_now()->st[j][1] = 0x60u;
        pat_step_out(j);
        if (j == cur)
            break;
    }
    rk_last = (uint8_t)cur;
    set_dirty = 1u;
}
static int playing_now(void)
{
    brk_status_t st;
    brk_status(&st);
    return st.playing;
}
static void midi_slice(int s, int on)    /* a note 48..63: as the white key, recorded with REC */
{
    if (on && ui.rec && playing_now())
        rec_slice((uint32_t)s);
    rk_midi = on ? rk_midi | 1u << (s & 31) : rk_midi & ~(1u << (s & 31));
    brk_key(s, on);
}
static void midi_drum(uint32_t l)        /* a drum note: the hit now, and with REC into its lane */
{
    if (l == LANE_KICK)
        kick_hit();
    else
        perc_hit(l == LANE_SNARE ? PV_SNARE : l == LANE_CLAP ? PV_CLAP : PV_HAT);
    if (ui.rec && playing_now()) {
        pat_now()->lane[l] |= (uint16_t)(1u << rec_at(16u, 1));
        pat_lanes_out();
        set_dirty = 1u;
    }
}
/* K1-K4 on a drum lane (SEQ): FILL n hits spread evenly (Euclidean, from the downbeat), ROTATE it a step,
 * CLEAR (left) or four on the floor (right), COPY the previous pattern's lane */
static void lane_knob(int i, int32_t d)
{
    static const char *const NAME[4] = {"FILL", "ROTATE", "LANE", "COPY"};
    uint32_t l = ui.seq_lane - SL_KICK, m = pat_now()->lane[l], n = 0u, k;
    char t[16];
    if (i != 1)
        undo_mark(UNDO_LANE + (uint32_t)i);
    if (i == 0) {
        for (k = m; k; k >>= 1)
            n += k & 1u;
        n = (uint32_t)clamp((int32_t)n + (d > 0 ? 1 : -1), 0, 16);
        for (m = 0u, k = 0u; k < 16u; k++)
            if (k * n % 16u < n)
                m |= 1u << k;
    } else if (i == 1)                   /* right: later */
        m = (d > 0 ? m << 1 | m >> 15 : m >> 1 | m << 15) & 0xFFFFu;
    else if (i == 2)
        m = d > 0 ? 0x1111u : 0u;
    else
        m = pats.p[(set.pattern + NPAT - 1u) % NPAT].lane[l];
    pat_now()->lane[l] = (uint16_t)m;
    pat_lanes_out();
    set_dirty = 1u;
    seq_value(i, t);
    app_say(NAME[i], i == 2 ? (m ? "4X4" : "CLEARED") : t);
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static void seq_key(uint32_t i)          /* a white key on SEQ: the step to edit, or a drum step on and off */
{
    char t[8];
    if (ui.seq_lane >= SL_KICK) {
        lane_toggle(ui.seq_lane - SL_KICK, i);
        return;
    }
    ui.seq_step = (uint8_t)(ui.seq_lane * 16u + i);
    seq_value(0, t);
    say_int("STEP", (int32_t)ui.seq_step + 1, "");
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static void seq_clear(int lane_only)     /* SEL + REC: on SEQ the lane, else what REC writes: the slices and the black keys
                                          * (the drum lanes kept: BREAK KAP FM-1) */
{
    pat_t *p = pat_now();
    uint32_t k;
    undo_mark(UNDO_CLEAR);
    if (!lane_only || ui.seq_lane < SL_KICK)
        for (k = 0; k < PAT_STEPS; k++)
            if (!lane_only || k / 16u == ui.seq_lane) {
                p->st[k][0] = 1u;
                p->st[k][1] = p->st[k][3] = 0u;   /* (and the pads REC wrote; the hat's OPEN marks kept but */
                p->st[k][2] &= 0x40u;    /* the drums' lanes kept) */
            }
    if (lane_only && ui.seq_lane >= SL_KICK) {
        p->lane[ui.seq_lane - SL_KICK] = 0u;
        if (ui.seq_lane == SL_HAT)
            for (k = 0; k < 16u; k++)
                hat_open_set(k, 0);
    }
    if (!lane_only)                      /* (the pads REC played, too) */
        pevs.n[set.pattern % NPAT] = 0u;
    pat_apply();
    set_dirty = 1u;
    app_say("CLEARED", lane_only ? SEQ_LANE_NAME[ui.seq_lane] : "SLICES AND PADS");
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static void seq_value(int i, char *t)    /* the step edited: SLICE, PITCH, HITS, REVERSE */
{
    const uint8_t *b = pat_now()->st[ui.seq_step % PAT_STEPS];
    t[0] = 0;
    if (ui.seq_lane >= SL_KICK) {        /* a drum lane: FILL (its hits), ROTATE, CLEAR / 4X4, COPY (from) */
        uint32_t m = pat_now()->lane[ui.seq_lane - SL_KICK], n = 0u;
        while (m) {
            n += m & 1u;
            m >>= 1;
        }
        if (i == 0) {
            int_text((int32_t)n, t);
            text_cat(t, " HITS");
        } else if (i == 1)
            text_cat(t, "< >");
        else if (i == 2)
            text_cat(t, "L CLR R 4X4");
        else {
            text_cat(t, "FROM P");
            int_text((int32_t)((set.pattern + NPAT - 1u) % NPAT) + 1, t + 6);
        }
        return;
    }
    if (i == 0) {
        if (b[0] < 2u)
            text_cat(t, b[0] ? "LOOP" : "OFF");
        else
            int_text(b[0] - 1, t);
    } else if (i == 1) {
        if (STEP_IS_KEY(b[1]))
            text_cat(t, b[1] & 0x20u ? "KEY HELD" : "KEY");   /* (REC's: the key's own pitch; turned: a pitch again) */
        else {
            int_text((int8_t)b[1], t);
            text_cat(t, " ST");
        }
    } else if (i == 2) {
        text_cat(t, "X");
        int_text(((b[2] >> 1) & 3u) + 1, t + 1);
    } else
        text_cat(t, b[2] & 1u ? "REVERSE" : "FORWARD");
}
static void seq_turn(int i, int32_t d)
{
    uint8_t *b = pat_now()->st[ui.seq_step % PAT_STEPS];
    char t[12];
    if (ui.seq_lane >= SL_KICK) {
        lane_knob(i, d);
        return;
    }
    if (i == 0)                          /* OFF, LOOP (follow the break), slices 1.. */
        b[0] = (uint8_t)clamp((int32_t)b[0] + d, 0, (int32_t)(n_slices() + 1u));
    else if (i == 1)
        b[1] = (uint8_t)(int8_t)clamp((STEP_IS_KEY(b[1]) ? 0 : (int8_t)b[1]) + d, -12, 12);
    else if (i == 2)
        b[2] = (uint8_t)((b[2] & ~6u) | (uint32_t)clamp((int32_t)((b[2] >> 1) & 3u) + (d > 0 ? 1 : -1), 0, 3) << 1);
    else
        b[2] = (uint8_t)((b[2] & ~1u) | (d > 0 ? 1u : 0u));
    pat_step_out(ui.seq_step % PAT_STEPS);
    set_dirty = 1u;
    seq_value(i, t);
    say_int("STEP", (int32_t)ui.seq_step + 1, "");
    app_say(ui.msg[0], t);
    ui.redraw |= RG_BLOCKS | RG_FOOT;    /* (the knobs' values too: they show the step) */
}
static void pattern_go(int32_t want)      /* pattern want (playing: at the loop's end); a program change out */
{
    midi_send3(0xC0u, (uint32_t)want, 0u, MO_PC);
    pat_bar = 0u;
    if (playing_now())
        pat_next = (int8_t)want;
    else {
        psn_take(set.pattern);           /* (the one left keeps its ARP keys; the new one's back) */
        set.pattern = (uint8_t)want;
        psn_apply(set.pattern);
        pat_apply();
        set_dirty = 1u;
    }
    say_int(playing_now() ? "NEXT PATTERN" : "PATTERN", want + 1, "");
    ui.redraw |= RG_HEAD | RG_BLOCKS | RG_FOOT;
}
/* SEL + SEQ (BREAK KAP FM-1, 21 Dec 2026): the pattern playing (its steps, lanes, kick, what REC played, its ARP keys) into
 * the next one, which comes in as PRESETS brings it (playing: at the loop's end); SEL + SAVE puts the next one back */
static void pattern_copy(void)
{
    uint32_t src = set.pattern % NPAT, dst = (src + 1u) % NPAT, k;
    char n[8] = "TO P";
    undo_mark_at(dst, UNDO_COPY);
    pats.p[dst] = pats.p[src];
    pevs.n[dst] = pevs.n[src];
    for (k = 0; k < BRK_PEV_N; k++)
        pevs.iv[dst][k] = pevs.iv[src][k];
    set.pat_kick[dst] = set.pat_kick[src];
    psn_take(src);
    psn_take(dst);
    set_dirty = 1u;
    int_text((int32_t)dst + 1, n + 4);
    app_say("COPY", n);
    pattern_go((int32_t)dst);
    app_say("COPY", n);        /* (over pattern_go's NEXT PATTERN) */
}
static void pattern_pick(int32_t d)      /* PRESETS: the next or previous pattern */
{
    int32_t cur = pat_next >= 0 ? pat_next : set.pattern;
    pattern_go((cur + (d > 0 ? 1 : (int32_t)NPAT - 1)) % (int32_t)NPAT);
}
static uint32_t keys_lit(const brk_status_t *st)   /* the white keys' lights on a lane's page (TAP: the beat) */
{
    if (ui.page == PG_TAP)
        return st->playing && st->bar16 >= 0 && !(st->bar16 & 3) ? 0xFFFFu : 0u;
    uint32_t m = 0u, l = ui.seq_lane >= SL_KICK ? ui.seq_lane - SL_KICK : NLANES, i;
    if (l < NLANES) {
        m = pat_now()->lane[l];
        if (st->playing && st->bar16 >= 0)
            m ^= 1u << st->bar16;
        return m;
    }
    for (i = 0; i < 16u; i++)            /* SEQ's break steps: the ones with a slice of their own */
        if (pat_now()->st[ui.seq_lane * 16u + i][0] >= 2u)
            m |= 1u << i;
    if (st->playing && st->step >= 0 && (uint32_t)st->step / 16u == ui.seq_lane)
        m ^= 1u << (st->step % 16);
    return m;
}
/* the drum lanes of the pattern playing (the SEQ, KICK and SNARE / HAT pages' lower strip): kick, snare and hat, 16
 * steps each, the lane the keys edit outlined, the step playing white */
static void draw_lanes(const brk_status_t *st, uint32_t sel)
{
    uint32_t l, i;
    char t[2];
    cv_begin(240, 52, C_BLACK);
    for (l = 0; l < NLANES; l++) {
        uint32_t m = pat_now()->lane[l];
        int32_t y = (int32_t)l * 12;
        t[0] = LANE_NAME[l][0];
        t[1] = 0;
        cv_text(2, y, &FONT_XS, t, l == sel ? C_HI : C_DIM);
        for (i = 0; i < 16u; i++) {
            int on = m >> i & 1u, now = st->playing && st->bar16 == (int8_t)i;
            int32_t x = 14 + (int32_t)i * 14;
            uint16_t c = now ? C_WHITE : on ? (l == sel ? C_BLOCK_HI : C_AMB) : (i & 3u) ? C_BLOCK : C_LINE;
            cv_rect(x, y + 1, 12, 10, c);
            if (on && l == LANE_HAT && hat_open(i))   /* the hat open: a hole in it */
                cv_rect(x + 3, y + 4, 6, 4, C_BLACK);
            if (now)
                cv_rect(x + 2, y + 3, 8, 6, on ? C_BLOCK_HI : C_BLOCK);
        }
    }
    cv_blit(0, 140);
}

/* the SEQ page: the break's 16 steps of the half the keys edit (each its slice, LOOP, or off; the step edited
 * outlined, the one playing lit), or a drum lane picked; then the lanes */
static void draw_seq(const brk_status_t *st)
{
    const pat_t *p = pat_now();
    uint32_t i;
    char t[24];
    cv_begin(240, 52, C_BLACK);
    t[0] = 'P';
    int_text((int32_t)set.pattern + 1, t + 1);
    text_cat(t, pat_next >= 0 ? " >" : "  ");
    text_cat(t, SEQ_LANE_NAME[ui.seq_lane % NSEQL]);
    cv_text(6, 0, &FONT_XS, t, C_GRAY);
    if (ui.rec)
        cv_text(234 - text_w(&FONT_XS, "REC"), 0, &FONT_XS, "REC", C_AMB);
    if (ui.seq_lane < SL_KICK)
        for (i = 0; i < 16u; i++) {
            uint32_t k = ui.seq_lane * 16u + i, v = p->st[k][0];
            int32_t x = 1 + (int32_t)i * 15;
            int now = st->playing && st->step == (int32_t)k, sel = k == ui.seq_step;
            cv_rect(x, 16, 13, 32, sel ? C_WHITE : now ? C_BLOCK_HI : (i & 3u) ? C_BLOCK : C_LINE);
            if (sel)
                cv_rect(x + 1, 17, 11, 30, now ? C_BLOCK_HI : C_BLOCK);
            t[0] = 0;
            if (v >= 2u)
                int_text((int32_t)v - 1, t);
            else
                text_cat(t, v ? "." : "-");
            cv_text(x + (13 - text_w(&FONT_XS, t)) / 2, 22, &FONT_XS, t, now ? C_BLACK : v >= 2u ? C_HI : C_GRAY);
            if (p->st[k][2] & 7u)        /* reversed or ratcheted: a mark */
                cv_rect(x + 3, 42, 7, 2, now ? C_BLACK : C_AMB);
        }
    else
        cv_text(6, 22, &FONT_XS, "THE KEYS: THIS LANE'S STEPS", C_DIM);
    cv_blit(0, 88);
    draw_lanes(st, ui.seq_lane >= SL_KICK ? ui.seq_lane - SL_KICK : NLANES);
}
