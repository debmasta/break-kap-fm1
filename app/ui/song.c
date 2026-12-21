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
 * Each song has its CHAIN of patterns (in the settings: it goes with the song): REC on SONGS writes it, a black key
 * 1-11 adding that pattern (the same key again at once: one more round, up to 16), SEL + REC clearing it; K2 turns it
 * on: PLAY starts on its first pattern and it runs, looping back to the start. SEL + PRESETS still forces a pattern
 * (the chain goes on from that pattern's entry). */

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
static uint8_t song_crec;                /* REC on SONGS: the black keys write the chain */
static uint32_t chain_key_t;             /* (the last black key written: when) */
static uint8_t chain_pos, chain_rep;     /* the entry playing, its round (0 ..) */
static uint8_t chain_was;                /* playing, at the last tick */
static int32_t chain_step = -1;          /* the step, at the last tick */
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
                    : song_crec ? "BLACK KEY: ADD   SEL+REC: CLEAR"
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
static void chain_start(void)            /* the chain from its first entry */
{
    chain_pos = 0u;
    chain_rep = 0u;
    if (set.chain_on && set.chain_n) {
        chain_jump(CH_PAT(0));
        chain_plan();
    }
}
static void chain_plan(void)             /* the next round's pattern asked (at the loop's end), if another */
{
    uint32_t n = set.chain_n, w;
    if (!n)
        return;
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
        if (ui.page == PG_SONG)
            ui.redraw |= RG_BLOCKS;
    } else if (on && st->playing && st->step >= 0 && chain_step >= 0 && st->step < chain_step) {   /* a round */
        if (chain_pos >= n)
            chain_pos = 0u;
        if (++chain_rep >= CH_ROUNDS(chain_pos)) {
            chain_pos = (uint8_t)((chain_pos + 1u) % n);
            chain_rep = 0u;
        }
        if (CH_PAT(chain_pos) != set.pattern)   /* another pattern forced (SEL + PRESETS): on from its entry */
            for (j = 1; j <= n; j++)
                if (CH_PAT((chain_pos + j) % n) == set.pattern) {
                    chain_pos = (uint8_t)((chain_pos + j) % n);
                    chain_rep = 0u;
                    break;
                }
        chain_plan();
        if (ui.page == PG_SONG)
            ui.redraw |= RG_BLOCKS;
    }
    chain_was = (uint8_t)st->playing;
    chain_step = st->step;
}
static void chain_key(uint32_t i, uint32_t now)   /* REC on SONGS: black key i written into the chain */
{
    char t[16];
    uint32_t n = set.chain_n;
    if (n && CH_PAT(n - 1u) == i && now - chain_key_t < 1500u && CH_ROUNDS(n - 1u) < 16u)
        set.chain[n - 1u] = (uint8_t)(set.chain[n - 1u] + 16u);
    else if (n < sizeof set.chain)
        set.chain[set.chain_n++] = (uint8_t)i;
    else {
        app_say("CHAIN", "FULL");
        return;
    }
    chain_key_t = now;
    n = set.chain_n;
    t[0] = 'P';
    t[1] = 0;
    int_text((int32_t)i + 1, t + 1);
    if (CH_ROUNDS(n - 1u) > 1u) {
        text_cat(t, " X");
        int_text((int32_t)CH_ROUNDS(n - 1u), t + tlen(t));
    }
    app_say("CHAIN", t);
    set_dirty = 1u;
    ui.redraw |= RG_BLOCKS;
}
static void chain_clear(void)
{
    set.chain_n = 0u;
    chain_pos = chain_rep = 0u;
    app_say("CHAIN", "CLEARED");
    set_dirty = 1u;
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
static void chain_switch(int32_t d)      /* K2 on SONGS */
{
    set.chain_on = d > 0;
    if (set.chain_on && !set.chain_n)
        app_say("CHAIN ON", "EMPTY");
    else
        app_say("CHAIN", set.chain_on ? "ON" : "OFF");
    if (set.chain_on) {                  /* (playing: from where it is) */
        chain_pos = 0u;
        chain_rep = 0u;
        if (set.chain_n && playing_now())
            chain_plan();
    }
    set_dirty = 1u;
    ui.redraw |= RG_BLOCKS | RG_FOOT;
}
/* the chain as the page shows it: entries from a little before the one playing, "1 1X2 3", the one playing marked */
static void chain_draw(int32_t y)
{
    uint32_t n = set.chain_n, e, from = 0u;
    int32_t x;
    x = cv_text(4, y, &FONT_XS, song_crec ? "REC" : "CHAIN", song_crec ? C_RECW : set.chain_on ? C_HI : C_DIM) + 6;
    if (!n) {
        cv_text(x, y, &FONT_XS, song_crec ? "BLACK KEYS: PATTERNS" : "EMPTY", C_DIM);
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
