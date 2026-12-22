/* SPDX-License-Identifier: MPL-2.0 */
/* BREAK KAP FM-1: SONGS (SEL + HOME). A song is the whole moment kept: the settings (the break, the tempo, the FX
 * chain, the keys, the pads, the ARP keys, the drums, the mixer), the 16 patterns with what REC played (their pads
 * and ARP effects) and each pattern's ARP keys. GLOBAL stays as it is (MIDI, Bluetooth, the click, the pitch's mode).
 * Fifteen of them, on the white keys 1-15, each three sectors of the data area (0xA5000 on, between the custom break
 * and the store objects): its header, then set, pats, pevs, psn as they are in RAM. The break is found again by its
 * name (the custom break moves the others along).
 *   a white key: that song shown; again: loaded (playing: at the loop's end, as a pattern)
 *   SAVE: the moment into the song shown (another's song: SAVE again to replace it)
 *   SEL + REC: the song shown cleared (twice)
 * Each song has its CHAIN of patterns (in the settings: it goes with the song): its own page, HOME's third (PG_CHAIN),
 * up to 32 places of a pattern and its rounds (1 .. 16):
 *   a white key: that place shown (the first empty one: the pattern playing added there); again: the chain from there
 *   SEL + a white key: that place taken out
 *   K1 the place, K2 its pattern, K3 its rounds, K4 the chain on or off
 *   REC: a black key 1-11 adds that pattern at the end (the same key again at once: one more round)
 *   SEL + REC: the chain cleared (twice; writing: at once)
 * On, PLAY starts it and it runs, looping. SEL + PRESETS still forces a pattern (the chain goes on from its place). */

#define SONGS 15u
#define SONG_BASE 0xA5000u               /* (CU_BASE's 14 sectors end here) */
#define SONG_SECT 3u
#define SONG_SIZE (SONG_SECT * 4096u)
#define SONG_MAGIC 0x31474E53u           /* "SNG1" */
typedef struct {
    uint32_t magic;
    uint32_t crc;                        /* (zlib's, over the data after the header) */
    uint16_t n_set, n_pat, n_pev, n_psn; /* each part's bytes (a song from another version: set may be shorter) */
    char brk[12];                        /* the break's name */
    uint16_t tempo_x10;
    uint8_t pattern, rsv;
} song_hdr_t;
_Static_assert(sizeof(song_hdr_t) == 32u, "the song's header");
_Static_assert(sizeof(song_hdr_t) + sizeof set + sizeof pats + sizeof pevs + sizeof psn <= SONG_SIZE,
               "a song in its three sectors");
_Static_assert(SONG_BASE >= CU_BASE + CU_CAP && SONG_BASE + SONGS * SONG_SIZE <= 0xD4000u,
               "the songs between the custom break and the store objects");

static uint16_t song_has;                /* bit i: song i is there, whole (song_scan) */
static uint8_t song_sel;                 /* the song shown (the white key) */
static int8_t song_next = -1;            /* a song asked while playing: it comes in at the loop's end */
static uint32_t song_arm_t;              /* the song shown tapped (load on the next tap), SAVE to replace, SEL + REC to
                                          * clear: when (plat_ms | 1), with which */
static uint8_t song_arm;                 /* 1 load, 2 replace, 3 clear */
static uint8_t song_crec;                /* REC on CHAIN: the black keys write it */
static uint32_t chain_key_t;             /* (the last black key written: when) */
static uint8_t chain_pos, chain_rep;     /* the entry playing, its round (0 ..) */
static uint8_t chain_was;                /* playing, at the last tick */
static int32_t chain_step = -1;          /* the step, at the last tick */
static uint16_t chain_held;              /* the black keys held that wrote it */
static uint8_t chain_sel;                /* the place shown (chain_n: the first empty one) */
static uint8_t chain_from;               /* the place PLAY starts from */
static int8_t chain_goto = -1;           /* a place asked while playing: next round */
static uint32_t chain_clr_t;             /* SEL + REC once: when (plat_ms | 1) */
static void chain_draw(int32_t y);
static void chain_start(void);
#define CH_PAT(e) ((uint32_t)set.chain[e] & 15u)
#define CH_ROUNDS(e) (((uint32_t)set.chain[e] >> 4) + 1u)

static const song_hdr_t *song_hdr(uint32_t i) { return (const song_hdr_t *)plat_data(SONG_BASE + i * SONG_SIZE); }
static int song_check(uint32_t i)
{
    const song_hdr_t *h = song_hdr(i);
    uint32_t n;
    if (!h || h->magic != SONG_MAGIC || h->n_set < SET_SIZE_MIN || h->n_set > sizeof set)
        return 0;
    n = (uint32_t)h->n_set + h->n_pat + h->n_pev + h->n_psn;
    return n <= SONG_SIZE - sizeof *h && crc32_of((const uint8_t *)(h + 1), n) == h->crc;
}
static void song_scan(void)
{
    uint32_t i;
    song_has = 0u;
    for (i = 0; i < SONGS; i++)
        if (song_check(i))
            song_has |= (uint16_t)(1u << i);
}

/* the moment into song i: its sectors erased, the parts written, the header last (a write cut short leaves none) */
static int song_save(uint32_t i)
{
    song_hdr_t h;
    uint32_t off = SONG_BASE + i * SONG_SIZE, k, n = 0u;
    const struct { const void *p; uint32_t n; } part[4] = {
        {&set, sizeof set}, {&pats, sizeof pats}, {&pevs, sizeof pevs}, {&psn, sizeof psn}};
    kmem_keep();                         /* (as SAVE: the kick playing's changes into KICK n) */
    psn_take(set.pattern);               /* (the ARP keys as they are: this pattern's) */
    set.song = (uint8_t)(i + 1u);
    for (k = 0; k < SONG_SECT; k++)
        if (plat_data_erase(off + k * 4096u))
            return -1;
    for (k = 0; k < 4u; k++) {
        if (plat_data_write(off + sizeof h + n, part[k].p, part[k].n))
            return -1;
        n += part[k].n;
    }
    h.magic = SONG_MAGIC;
    h.crc = crc32_of(plat_data(off + sizeof h), n);
    h.n_set = (uint16_t)sizeof set;
    h.n_pat = (uint16_t)sizeof pats;
    h.n_pev = (uint16_t)sizeof pevs;
    h.n_psn = (uint16_t)sizeof psn;
    {
        const char *nm = break_name(set.brk);
        uint32_t z = 0u;
        for (k = 0; k < 12u; k++) {
            z |= !nm[k];
            h.brk[k] = z ? 0 : nm[k];
        }
    }
    h.tempo_x10 = set.tempo_x10;
    h.pattern = set.pattern;
    h.rsv = 0u;
    if (plat_data_write(off, &h, sizeof h))
        return -1;
    song_scan();
    return song_has >> i & 1u ? 0 : -1;
}

static int song_clear(uint32_t i)
{
    int r = plat_data_erase(SONG_BASE + i * SONG_SIZE);
    song_scan();
    if (set.song == i + 1u)
        set.song = 0u;
    return r;
}

/* song i, all of it, as the moment playing (GLOBAL kept); its break asked by its name */
static int song_load(uint32_t i)
{
    const song_hdr_t *h = song_hdr(i);
    const uint8_t *d = (const uint8_t *)(h + 1);
    const settings_t *fs = (const settings_t *)d;
    uint8_t clk_in = set.clk_in, clk_out = set.clk_out, ble_off = set.ble_off, midi_to = set.midi_to,
            pitch_keep = set.pitch_keep, grain_ms = set.grain_ms, snap = set.snap, bta_on = set.bta_on,
            bta_rsv = set.bta_rsv, click = set.click, midi_ch = set.midi_ch, midi_out = set.midi_out,
            brk_was = set.brk;
    int16_t sync_ofs = set.sync_ofs;
    uint32_t b, k, brk;
    if (!(song_has >> i & 1u) || !song_check(i) || fs->magic != SET_MAGIC || fs->tempo_x10 < 400u ||
        fs->tempo_x10 > 3000u || fs->swing < 50u || fs->swing > 75u)
        return -1;
    settings_defaults();                 /* (what an older song doesn't reach keeps these) */
    for (k = 0; k < h->n_set; k++)
        ((uint8_t *)&set)[k] = d[k];
    settings_grown(h->n_set);
    d += h->n_set;
    set.clk_in = clk_in;                 /* GLOBAL: as it is */
    set.clk_out = clk_out;
    set.ble_off = ble_off;
    set.midi_to = midi_to;
    set.pitch_keep = pitch_keep;
    set.grain_ms = grain_ms;
    set.snap = snap;
    set.bta_on = bta_on;
    set.bta_rsv = bta_rsv;
    set.click = click;
    set.sync_ofs = sync_ofs;
    set.midi_ch = midi_ch;
    set.midi_out = midi_out;
    if (h->n_pat == sizeof pats && ((const uint32_t *)d)[0] == PAT_MAGIC) {
        for (k = 0; k < sizeof pats; k++)
            ((uint8_t *)&pats)[k] = d[k];
    } else
        pat_defaults();
    d += h->n_pat;
    if (h->n_pev == sizeof pevs && ((const uint32_t *)d)[0] == PEV_MAGIC) {
        for (k = 0; k < sizeof pevs; k++)
            ((uint8_t *)&pevs)[k] = d[k];
    } else
        pev_defaults();
    d += h->n_pev;
    if (h->n_psn == sizeof psn && ((const uint32_t *)d)[0] == PSN_MAGIC) {
        for (k = 0; k < sizeof psn; k++)
            ((uint8_t *)&psn)[k] = d[k];
    } else
        psn_defaults();
    brk = set.brk < n_breaks ? set.brk : brk_was;   /* the break: by its name, else where it was */
    for (b = 0; b < n_breaks; b++) {
        const char *nm = break_name(b);
        for (k = 0; k < 12u && nm[k] == h->brk[k] && nm[k]; k++)
            ;
        if (k == 12u || (nm[k] == h->brk[k] && !nm[k])) {
            brk = b;
            break;
        }
    }
    set.brk = brk_was;
    set.pattern %= NPAT;
    set.song = (uint8_t)(i + 1u);
    pat_next = -1;
    if (brk != brk_was)
        break_ask(brk);
    settings_apply();
    pat_apply();
    chain_sel = chain_from = 0u;
    chain_start();                       /* (its chain from the start) */
    set_dirty = 1u;
    return 0;
}

/* the song page's white key i (0..15) */
static void song_key(uint32_t i, uint32_t now)
{
    char t[24];
    if (i >= SONGS)
        return;
    t[0] = 0;
    if (i == song_sel && song_arm == 1u && now - song_arm_t < 5000u && song_has >> i & 1u) {
        song_arm = 0u;
        if (playing_now()) {
            song_next = (int8_t)i;
            say_int("NEXT SONG", (int32_t)i + 1, "");
        } else if (song_load(i) == 0)
            say_int("SONG", (int32_t)i + 1, "");
        else
            app_say("SONG", "FAILED");
        ui.redraw |= RG_ALL;
        return;
    }
    song_sel = (uint8_t)i;
    song_arm = song_has >> i & 1u ? 1u : 0u;
    song_arm_t = now | 1u;
    text_cat(t, "SONG ");
    int_text((int32_t)i + 1, t + 5);
    app_say(t, song_has >> i & 1u ? "AGAIN TO LOAD" : "EMPTY");
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static void song_turn(int32_t d)         /* K1 / ALGORITHM: the song shown */
{
    char t[24];
    song_sel = (uint8_t)(((int32_t)song_sel + (d > 0 ? 1 : (int32_t)SONGS - 1)) % (int32_t)SONGS);
    song_arm = 0u;
    t[0] = 0;
    text_cat(t, "SONG ");
    int_text((int32_t)song_sel + 1, t + 5);
    if (song_has >> song_sel & 1u) {
        char nm[13];
        uint32_t k;
        for (k = 0; k < 12u; k++)
            nm[k] = song_hdr(song_sel)->brk[k];
        nm[12] = 0;
        app_say(t, nm);
    } else
        app_say(t, "EMPTY");
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static void song_save_key(uint32_t now)  /* SAVE on SONGS */
{
    char t[24];
    t[0] = 0;
    text_cat(t, "SONG ");
    int_text((int32_t)song_sel + 1, t + 5);
    if (song_has >> song_sel & 1u && set.song != song_sel + 1u && !(song_arm == 2u && now - song_arm_t < 5000u)) {
        song_arm = 2u;
        song_arm_t = now | 1u;
        app_say(t, "SAVE AGAIN");
        ui.redraw |= RG_BLOCKS;
        return;
    }
    song_arm = 0u;
    app_say(t, song_save(song_sel) == 0 ? "SAVED" : "FAILED");
    ui.redraw |= RG_ALL;
}
static void song_clear_key(uint32_t now) /* SEL + REC on SONGS */
{
    char t[24];
    t[0] = 0;
    text_cat(t, "SONG ");
    int_text((int32_t)song_sel + 1, t + 5);
    if (!(song_has >> song_sel & 1u)) {
        app_say(t, "EMPTY");
        return;
    }
    if (!(song_arm == 3u && now - song_arm_t < 5000u)) {
        song_arm = 3u;
        song_arm_t = now | 1u;
        app_say(t, "CLEAR AGAIN");
        ui.redraw |= RG_BLOCKS;
        return;
    }
    song_arm = 0u;
    app_say(t, song_clear(song_sel) == 0 ? "CLEARED" : "FAILED");
    ui.redraw |= RG_ALL;
}
static uint32_t songs_lit(void)          /* the white keys lit: the songs there */
{
    return song_has;
}

/* the page: the fifteen songs as the keys 1-15, five by three, the one shown outlined, the one loaded lit; under them,
 * the one shown (its break, its tempo) and what to press. Three strips of the screen's rows 44..191 */
static void draw_songs(void)
{
    uint32_t band, i;
    for (band = 0; band < 3u; band++) {
        int32_t top = 44 + (int32_t)band * 60, h = band < 2u ? 60 : 28;
        cv_begin(240, (uint32_t)h, C_BLACK);
        cv_oy = -top;
        for (i = 0; i < SONGS; i++) {
            int32_t x = 1 + (int32_t)(i % 5u) * 48, y = 48 + (int32_t)(i / 5u) * 34;
            int has = (int)(song_has >> i & 1u), cur = set.song == i + 1u, sel = i == song_sel;
            uint16_t ink = cur ? C_BLACK : has ? C_HI : C_DIM;
            char n[4];
            n[0] = 0;
            int_text((int32_t)i + 1, n);
            cv_rect(x, y, 46, 31, cur ? C_HI : has ? C_BLOCK : C_BLACK);
            if (sel || !has) {           /* (outlined: the one shown white, an empty one a line) */
                uint16_t c = sel ? C_WHITE : C_LINE;
                cv_rect(x, y, 46, 1 + sel, c);
                cv_rect(x, y + 30 - sel, 46, 1 + sel, c);
                cv_rect(x, y, 1 + sel, 31, c);
                cv_rect(x + 45 - sel, y, 1 + sel, 31, c);
            }
            cv_text(x + 4, y + 3, &FONT_T, n, ink);
            if (has) {
                const song_hdr_t *sh = song_hdr(i);
                char bpm[8];
                bpm[0] = 0;
                int_text((int32_t)(sh->tempo_x10 + 5u) / 10, bpm);
                cv_text(x + 4, y + 18, &FONT_XS, bpm, cur ? C_BLACK : C_GRAY);
                if (song_next == (int8_t)i)
                    cv_text(x + 30, y + 3, &FONT_T, ">", ink);
            }
        }
        {                                /* the one shown */
            char t[32];
            uint32_t s = song_sel;
            t[0] = 0;
            text_cat(t, "SONG ");
            int_text((int32_t)s + 1, t + 5);
            cv_text(4, 152, &FONT_T, t, C_WHITE);
            if (song_has >> s & 1u) {
                const song_hdr_t *sh = song_hdr(s);
                char nm[13], bp[16];
                uint32_t k;
                for (k = 0; k < 12u; k++)
                    nm[k] = sh->brk[k];
                nm[12] = 0;
                cv_text(70, 152, &FONT_T, nm, C_HI);
                bp[0] = 0;
                tenths_text(sh->tempo_x10, bp);
                text_cat(bp, " BPM");
                cv_text(170, 152, &FONT_XS, bp, C_GRAY);
            } else
                cv_text(70, 152, &FONT_T, "EMPTY", C_DIM);
            chain_draw(168);
            cv_text(4, 181, &FONT_XS,
                    song_arm == 2u ? "SAVE AGAIN: REPLACE" : song_arm == 3u ? "SEL+REC AGAIN: CLEAR"
                    : song_has >> s & 1u ? "KEY AGAIN: LOAD   SAVE: KEEP HERE" : "SAVE: KEEP THIS MOMENT HERE",
                    song_arm >= 2u ? C_AMB : C_DIM);
        }
        cv_oy = 0;
        cv_blit(0, (uint32_t)top);
    }
}

/* ---- the CHAIN ---- */

static uint32_t tlen(const char *t)
{
    uint32_t n = 0u;
    while (t[n])
        n++;
    return n;
}

static void chain_jump(uint32_t want)    /* the pattern now (the chain's start), as pattern_go stopped */
{
    if (want == set.pattern || want >= NPAT)
        return;
    psn_take(set.pattern);
    set.pattern = (uint8_t)want;
    psn_apply(set.pattern);
    pat_apply();
    pat_next = -1;
}
static void chain_plan(void);
static void chain_start(void)            /* the chain from its first place (or the one asked) */
{
    if (chain_from >= set.chain_n)
        chain_from = 0u;
    chain_pos = chain_from;
    chain_rep = 0u;
    chain_goto = -1;
    if (set.chain_on && set.chain_n) {
        chain_jump(CH_PAT(chain_pos));
        chain_plan();
    }
}
static void chain_plan(void)             /* the next round's pattern asked (at the loop's end), if another */
{
    uint32_t n = set.chain_n, w;
    if (!n)
        return;
    if (chain_goto >= 0 && (uint32_t)chain_goto < n) {   /* (a place asked: it, whatever was) */
        w = CH_PAT(chain_goto);
        pat_next = w != set.pattern ? (int8_t)w : -1;
        return;
    }
    if (chain_pos >= n)
        chain_pos = (uint8_t)(n - 1u);
    w = chain_rep + 1u < CH_ROUNDS(chain_pos) ? CH_PAT(chain_pos) : CH_PAT((chain_pos + 1u) % n);
    if (w != set.pattern && pat_next < 0)
        pat_next = (int8_t)w;
}
/* every pass of the main loop (before the pattern's switch): the chain followed, round by round */
static void chain_tick(const brk_status_t *st)
{
    uint32_t n = set.chain_n, j;
    int on = set.chain_on && n;
    if (on && st->playing && !chain_was) {   /* PLAY: from its first entry */
        chain_start();
        if (ui.page == PG_SONG || ui.page == PG_CHAIN)
            ui.redraw |= RG_BLOCKS;
    } else if (on && st->playing && st->step >= 0 && chain_step >= 0 && st->step < chain_step) {   /* a round */
        if (chain_pos >= n)
            chain_pos = 0u;
        if (chain_goto >= 0 && (uint32_t)chain_goto < n) {
            chain_pos = (uint8_t)chain_goto;
            chain_rep = 0u;
        } else if (++chain_rep >= CH_ROUNDS(chain_pos)) {
            chain_pos = (uint8_t)((chain_pos + 1u) % n);
            chain_rep = 0u;
        }
        chain_goto = -1;
        if (CH_PAT(chain_pos) != set.pattern)   /* another pattern forced (SEL + PRESETS): on from its entry */
            for (j = 1; j <= n; j++)
                if (CH_PAT((chain_pos + j) % n) == set.pattern) {
                    chain_pos = (uint8_t)((chain_pos + j) % n);
                    chain_rep = 0u;
                    break;
                }
        chain_plan();
        if (ui.page == PG_SONG || ui.page == PG_CHAIN)
            ui.redraw |= RG_BLOCKS;
    }
    chain_was = (uint8_t)st->playing;
    chain_step = st->step;
}
static void chain_edited(void)           /* the chain changed: what comes next asked again */
{
    if (chain_sel > set.chain_n)
        chain_sel = set.chain_n;
    if (chain_sel >= sizeof set.chain)
        chain_sel = (uint8_t)(sizeof set.chain - 1u);
    if (set.chain_on && playing_now()) {
        if (chain_goto >= (int32_t)set.chain_n)
            chain_goto = -1;
        pat_next = -1;
        chain_plan();
    }
    set_dirty = 1u;
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static void chain_say(uint32_t e)        /* "PLACE 3", "P2 X2" */
{
    char w[12], t[12];
    w[0] = t[0] = 0;
    text_cat(w, "PLACE ");
    int_text((int32_t)e + 1, w + 6);
    if (e < set.chain_n) {
        text_cat(t, "P");
        int_text((int32_t)CH_PAT(e) + 1, t + 1);
        if (CH_ROUNDS(e) > 1u) {
            text_cat(t, " X");
            int_text((int32_t)CH_ROUNDS(e), t + tlen(t));
        }
    } else
        text_cat(t, "EMPTY");
    app_say(w, t);
}
static int chain_add(uint32_t pat)       /* at the end, one round, shown */
{
    if (set.chain_n >= sizeof set.chain) {
        app_say("CHAIN", "FULL");
        return 0;
    }
    chain_sel = set.chain_n;
    set.chain[set.chain_n++] = (uint8_t)(pat & 15u);
    return 1;
}
static void chain_key(uint32_t i, uint32_t now)   /* REC on CHAIN: black key i's pattern written at the end */
{
    uint32_t n = set.chain_n;
    if (n && CH_PAT(n - 1u) == i && now - chain_key_t < 1500u && CH_ROUNDS(n - 1u) < 16u) {
        set.chain[n - 1u] = (uint8_t)(set.chain[n - 1u] + 16u);
        chain_sel = (uint8_t)(n - 1u);
    } else if (!chain_add(i))
        return;
    chain_key_t = now;
    chain_say(chain_sel);
    chain_edited();
}
static void chain_switch(int32_t d)      /* K4 */
{
    int was = set.chain_on;
    set.chain_on = d > 0;
    app_say("CHAIN", !set.chain_on ? "OFF" : set.chain_n ? "ON" : "EMPTY");
    if (set.chain_on && !was) {          /* (playing: this round, then on from the pattern's place, or the first) */
        chain_pos = chain_from < set.chain_n ? chain_from : 0u;
        chain_rep = 0u;
        chain_goto = playing_now() && set.chain_n && CH_PAT(chain_pos) != set.pattern ? (int8_t)chain_pos : -1;
    } else if (!set.chain_on) {
        chain_goto = -1;
        if (was)
            pat_next = -1;
    }
    chain_edited();
}
static void chain_place(uint32_t k, uint32_t sel)   /* white key k (of the 16 places shown lit), SEL held or not */
{
    uint32_t e = (chain_sel & 16u) + k, j;
    if (sel) {                           /* taken out: the ones after it close up */
        if (e >= set.chain_n)
            return;
        for (j = e; j + 1u < set.chain_n; j++)
            set.chain[j] = set.chain[j + 1u];
        set.chain_n--;
        if (e < chain_pos)
            chain_pos--;
        if (e < chain_from)
            chain_from--;
        chain_goto = -1;
        chain_sel = (uint8_t)e;
        app_say("PLACE", "REMOVED");
        chain_edited();
        return;
    }
    if (e >= set.chain_n) {              /* an empty one: the pattern playing, at the end */
        if (chain_add(set.pattern))
            chain_say(chain_sel);
        chain_edited();
        return;
    }
    if (e == chain_sel) {                /* again: the chain from here */
        chain_from = (uint8_t)e;
        set.chain_on = 1u;
        if (playing_now())
            chain_goto = (int8_t)e;
        else
            chain_start();
        say_int("CHAIN FROM", (int32_t)e + 1, "");
        chain_edited();
        return;
    }
    chain_sel = (uint8_t)e;
    chain_say(e);
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static void chain_turn(uint32_t k, int32_t d)   /* K1 .. K4 */
{
    uint32_t e = chain_sel;
    if (k == 3u) {
        chain_switch(d);
        return;
    }
    if (k == 0u) {
        int32_t top = set.chain_n < sizeof set.chain ? (int32_t)set.chain_n : (int32_t)sizeof set.chain - 1;
        chain_sel = (uint8_t)clamp((int32_t)e + (d > 0 ? 1 : -1), 0, top);
        chain_say(chain_sel);
        ui.redraw |= RG_BLOCKS | RG_FOOT;
        return;
    }
    if (e >= set.chain_n) {              /* (an empty place: a turn puts the pattern playing there) */
        if (!chain_add(set.pattern))
            return;
    } else if (k == 1u)
        set.chain[e] = (uint8_t)((set.chain[e] & 0xF0u) | (uint32_t)clamp((int32_t)CH_PAT(e) + (d > 0 ? 1 : -1), 0,
                                                                         (int32_t)NPAT - 1));
    else
        set.chain[e] = (uint8_t)(CH_PAT(e) | ((uint32_t)clamp((int32_t)CH_ROUNDS(e) + (d > 0 ? 1 : -1), 1, 16) - 1u) << 4);
    chain_say(chain_sel);
    chain_edited();
}
static void chain_clear_key(uint32_t now)   /* SEL + REC on CHAIN */
{
    if (!song_crec && set.chain_n && !(chain_clr_t && now - chain_clr_t < 5000u)) {
        chain_clr_t = now | 1u;
        app_say("CHAIN", "CLEAR AGAIN");
        return;
    }
    chain_clr_t = 0u;
    set.chain_n = 0u;
    chain_pos = chain_rep = chain_sel = chain_from = 0u;
    chain_goto = -1;
    pat_next = -1;
    app_say("CHAIN", "CLEARED");
    chain_edited();
}
static uint32_t chain_lit(void)          /* the white keys lit: the places filled; the one playing blinks on the steps */
{
    uint32_t h = chain_sel & 16u, n = set.chain_n > h ? set.chain_n - h : 0u;
    uint32_t m = n >= 16u ? 0xFFFFu : (1u << n) - 1u;
    if (set.chain_on && playing_now() && set.chain_n && (chain_pos & 16u) == h && chain_step >= 0 && chain_step & 2)
        m ^= 1u << (chain_pos & 15u);
    return m;
}

/* the page: the 32 places, eight by four, as the white keys (the half they play brighter): each its pattern, big, and
 * its rounds; the one playing lit, filling as its rounds go; the one shown outlined. Under them the place shown and
 * how long the chain is */
static void draw_chain_page(const brk_status_t *st)
{
    uint32_t band, e, n = set.chain_n, on = set.chain_on && n, rounds = 0u;
    for (e = 0; e < n; e++)
        rounds += CH_ROUNDS(e);
    for (band = 0; band < 3u; band++) {
        int32_t top = 44 + (int32_t)band * 60, h = band < 2u ? 60 : 28;
        char t[32];
        cv_begin(240, (uint32_t)h, C_BLACK);
        cv_oy = -top;
        for (e = 0; e < sizeof set.chain; e++) {
            int32_t x = 1 + (int32_t)(e % 8u) * 30, y = 46 + (int32_t)(e / 8u) * 29;
            int has = e < n, keys = (e & 16u) == (chain_sel & 16u), sel = e == chain_sel;
            int cur = on && st->playing && e == chain_pos;
            uint16_t c = sel ? C_WHITE : keys ? C_DIM : C_LINE;
            if (has)
                cv_rect(x, y, 28, 27, C_BLOCK);
            if (cur) {                   /* (lit up to where it is, of all its rounds) */
                uint32_t len = pat_len() * CH_ROUNDS(e), at = chain_rep * pat_len() + (st->step > 0 ? (uint32_t)st->step : 0u);
                cv_rect(x, y, (int32_t)(28u * (at + 1u) / (len ? len : 1u)), 27, C_AMB);
            }
            if (sel || !has) {
                cv_rect(x, y, 28, 1 + sel, c);
                cv_rect(x, y + 26 - sel, 28, 1 + sel, c);
                cv_rect(x, y, 1 + sel, 27, c);
                cv_rect(x + 27 - sel, y, 1 + sel, 27, c);
            }
            t[0] = 0;
            if (has) {
                int_text((int32_t)CH_PAT(e) + 1, t);
                cv_text(x + (28 - text_w(&FONT_T, t)) / 2, y + (CH_ROUNDS(e) > 1u ? 2 : 8), &FONT_T, t,
                        cur ? C_WHITE : C_HI);
                if (CH_ROUNDS(e) > 1u) {
                    t[0] = 'X';
                    int_text((int32_t)CH_ROUNDS(e), t + 1);
                    cv_text(x + (28 - text_w(&FONT_XS, t)) / 2, y + 15, &FONT_XS, t, cur ? C_WHITE : C_GRAY);
                }
                if (e == (chain_goto >= 0 ? (uint32_t)chain_goto : chain_from) && (e || chain_goto >= 0))
                    cv_text(x + 3, y + 3, &FONT_XS, ">", cur ? C_WHITE : C_HI);   /* (PLAY from here, or next) */
            }
        }
        t[0] = 0;
        if (song_crec) {
            int32_t x = cv_text(4, 165, &FONT_T, "REC", C_RECW) + 8;
            cv_text(x, 166, &FONT_XS, "BLACK KEYS ADD PATTERNS 1-11", C_WHITE);
        } else if (!n)
            cv_text(4, 166, &FONT_XS, "A WHITE KEY ADDS THIS PATTERN", C_WHITE);
        else {
            uint32_t s = rounds * pat_len() * 150u / set.tempo_x10;   /* (a step: a 16th) */
            int32_t x = cv_text(4, 165, &FONT_T, on ? "CHAIN ON" : "CHAIN OFF", on ? C_HI : C_DIM) + 10;
            int_text((int32_t)rounds, t);
            text_cat(t, rounds > 1u ? " LOOPS  " : " LOOP  ");
            int_text((int32_t)(s / 60u), t + tlen(t));
            text_cat(t, s % 60u < 10u ? ":0" : ":");
            int_text((int32_t)(s % 60u), t + tlen(t));
            cv_text(x, 166, &FONT_XS, t, C_WHITE);
        }
        cv_text(4, 181, &FONT_XS, song_crec ? "SAME KEY: ONE MORE LOOP" : n ? "KEY AGAIN: PLAY FROM   SEL+KEY: OUT"
                : "OR REC AND THE BLACK KEYS", C_DIM);
        cv_oy = 0;
        cv_blit(0, (uint32_t)top);
    }
}
/* the chain as the page shows it: entries from a little before the one playing, "1 1X2 3", the one playing marked */
static void chain_draw(int32_t y)
{
    uint32_t n = set.chain_n, e, from = 0u;
    int32_t x;
    x = cv_text(4, y, &FONT_XS, "CHAIN", set.chain_on ? C_HI : C_DIM) + 6;
    if (!n) {
        cv_text(x, y, &FONT_XS, "EMPTY", C_DIM);
        return;
    }
    if (set.chain_on && chain_pos > 2u && n > 9u)
        from = chain_pos - 2u;
    for (e = from; e < n && x < 228; e++) {
        char t[8];
        int cur = set.chain_on && playing_now() && e == chain_pos;
        t[0] = 0;
        int_text((int32_t)CH_PAT(e) + 1, t);
        if (CH_ROUNDS(e) > 1u) {
            text_cat(t, "X");
            int_text((int32_t)CH_ROUNDS(e), t + tlen(t));
        }
        if (cur)
            cv_rect(x - 2, y - 1, text_w(&FONT_XS, t) + 4, 10, C_HI);
        x = cv_text(x, y, &FONT_XS, t, cur ? C_BLACK : set.chain_on ? C_WHITE : C_GRAY) + 6;
    }
    if (e < n)
        cv_text(230, y, &FONT_XS, ">", C_DIM);
}

/* ---- launched from a sequencer (Ableton's clips): program changes while its clock leads ---- */

static void pat_switch(uint32_t p)       /* the pattern now, whatever plays */
{
    psn_take(set.pattern);
    set.pattern = (uint8_t)p;
    pat_next = -1;
    pat_bar = 0u;
    psn_apply(set.pattern);
    pat_apply();
    set_dirty = 1u;
    ui.redraw |= RG_HEAD | RG_BLOCKS | RG_FOOT;
}
/* pattern n on the bar, from its first step: at a bar's start (its first four 16ths: the message a little late, or the
 * loop ahead by the SYNC OFFSET) at once, else at the next bar. The clips lead: the chain is off. 0: no clock, not
 * playing (pattern_go's) */
static int pc_launch(uint32_t n)
{
    brk_status_t st;
    if (!ext_active())
        return 0;
    if (set.chain_on) {
        set.chain_on = 0u;
        chain_goto = -1;
        ui.redraw |= RG_BLOCKS | RG_FOOT;
    }
    brk_status(&st);
    if (!ext.run || !playing_now())
        return 0;
    say_int("PATTERN", (int32_t)n + 1, "");
    if (ext.n < 4u && !ext.spp) {        /* just started: from the top with it */
        pat_switch(n);
        ext.hard = 3u;
        brk_play(0);
        brk_play(1);
    } else if (st.step >= 0 && (st.step & 15) < 4) {
        pat_switch(n);
        if (st.step >= 16)
            brk_other_bar();
    } else {
        pat_next = (int8_t)n;
        pat_bar = 1u;
        ui.redraw |= RG_HEAD;
    }
    return 1;
}
static void pc_song(uint32_t n)          /* song n (playing: at the loop's end) */
{
    if (n >= SONGS || !(song_has >> n & 1u))
        return;
    if (playing_now()) {
        song_next = (int8_t)n;
        say_int("NEXT SONG", (int32_t)n + 1, "");
    } else if (song_load(n) == 0)
        say_int("SONG", (int32_t)n + 1, "");
    ui.redraw |= RG_ALL;
}
