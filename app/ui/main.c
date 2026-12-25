/* SPDX-License-Identifier: MPL-2.0 */
/* CHOPPAH: the controls (knobs, keys, buttons), the lights, the foot and the frame. (Part of app.c's unity:
 * included there in order.) */

static void tap_or_ext(uint32_t now)     /* a tap (ENV on TAP, a white key on TAP); an outside clock has the tempo */
{
    if (ext_active())
        app_say("TEMPO", "EXT CLOCK");
    else
        tap_tempo(now);
}
static void tap_knob(int k, int32_t d)   /* TAP: K1 the tempo, K2 finer, K3 half or double */
{
    char t[16];
    int32_t v = set.tempo_x10;
    if (ext_active()) {
        app_say("TEMPO", "EXT CLOCK");
        return;
    }
    if (k == EN_K1)
        v += d * 10;
    else if (k == EN_K2)
        v += d;
    else if (k == EN_K3)
        v = d > 0 ? v * 2 : v / 2;
    else {                               /* K4: the metronome's click, its level: 0 off .. 100 % */
        set.click = (uint8_t)clamp((int32_t)set.click + d * 5, 0, 100);
        changed();
        if (set.click)
            say_int("CLICK", set.click, "%");
        else
            app_say("CLICK", "OFF");
        ui.redraw |= RG_BLOCKS;
        return;
    }
    set.tempo_x10 = (uint16_t)clamp(v, 400, 3000);
    changed();
    tenths_text(set.tempo_x10, t);
    app_say("BPM", t);
    ui.redraw |= RG_BLOCKS;
}

static void knob_turn(int k, int32_t d)
{
    brk_fx_t *f = &set.fx;
    if (ui.page == PG_ARP) {             /* the shown black key's effect (as the FX page's view) */
        fx_knob_turn(fxk(), k - EN_K1, d);
        return;
    }
    if (ui.page == PG_TAP) {
        tap_knob(k, d);
        return;
    }
    if (ui.page == PG_SONG) {            /* SONGS: K1 the song shown */
        if (k == EN_K1)
            song_turn(d);
        return;
    }
    if (ui.page == PG_CHAIN) {
        chain_turn((uint32_t)(k - EN_K1), d);
        return;
    }
    if (ui.page == PG_GLOBAL) {
        global_turn(k - EN_K1, d);
        return;
    }
    if (ui.page == PG_KICK) {
        kick_knob_turn(k - EN_K1, d);
        return;
    }
    if (ui.page == PG_SEQ) {
        seq_turn(k - EN_K1, d);
        return;
    }
    if (ui.page == PG_PERC) {
        perc_turn(k - EN_K1, d);
        return;
    }
    if (ui.page == PG_MIX) {             /* LEVELS: break, kick, snare and hat, FX; GROOVE: swing, the drums' route */
        char t[16];
        if (ui.mpage) {
            if (k == EN_K1) {
                set.swing = (uint8_t)clamp((int32_t)set.swing + d, 50, 75);
                say_int("SWING", set.swing, "%");
            } else if (k == EN_K2) {
                set.drums_chain = d > 0 ? 0u : 1u;   /* right: around the chain, left: through it */
                app_say("DRUMS", set.drums_chain ? "THRU FX" : "AROUND FX");
            } else
                return;
        } else if (k == EN_K1) {
            set.brk_level = (uint8_t)clamp((int32_t)set.brk_level + d * 2, 0, 100);
            say_int("BREAK", set.brk_level, "%");
        } else if (k == EN_K2) {
            set.kick.volume = knob_f(set.kick.volume, d, 0.02f, 0.0f, 1.0f);
            pct_text(set.kick.volume, t);
            app_say("KICK", t);
        } else if (k == EN_K3) {         /* PERC: the snare and the hat */
            set.perc.volume = knob_f(set.perc.volume, d, 0.02f, 0.0f, 1.0f);
            say_int("PERC", (int32_t)(set.perc.volume * 100.0f + 0.5f), "%");
        } else {                         /* FX: the whole chain against the dry sound */
            f->wet = knob_f(f->wet, d, 0.02f, 0.0f, 1.0f);
            say_int("FX", (int32_t)(f->wet * 100.0f + 0.5f), "%");
        }
        ui.redraw |= RG_BLOCKS;
    } else if (ui.page == PG_HOME) {
        if (k == EN_K1) {                /* the gate: how much of every slice sounds (complexity: GENERATOR) */
            set.gate = (uint8_t)clamp((int32_t)(set.gate ? set.gate : 100u) + d * 5, 5, 100);
            if (set.gate >= 100u)
                app_say("GATE", "OFF");
            else
                say_int("GATE", set.gate, "%");
        } else if (k == EN_K2) {         /* the break's DJ filter: left low-pass, right high-pass */
            f->dj = knob_f(f->dj, d, 0.02f, -1.0f, 1.0f);
            say_int("DJ FILTER", (int32_t)(f->dj * 100.0f), "");
        } else if (k == EN_K3) {         /* FX: the MIXER's, here to ride */
            f->wet = knob_f(f->wet, d, 0.02f, 0.0f, 1.0f);
            say_int("FX", (int32_t)(f->wet * 100.0f + 0.5f), "%");
        } else {                         /* COMPLEXITY: the GENERATOR's */
            set.gen.complexity = knob_f(set.gen.complexity, d, 0.02f, 0.0f, 1.0f);
            say_int("COMPLEXITY", (int32_t)(set.gen.complexity * 100.0f), "%");
        }
    } else if (ui.page == PG_GEN) {
        float *p = k == EN_K1 ? &set.gen.complexity : k == EN_K2 ? &set.gen.anchor : k == EN_K3 ? &set.gen.roll
                 : &set.gen.fill;
        static const char *const N[4] = {"COMPLEXITY", "ANCHOR", "ROLL", "FILL"};
        *p = knob_f(*p, d, 0.02f, 0.0f, 1.0f);
        say_int(N[k - EN_K1], (int32_t)(*p * 100.0f), "%");
    } else {                             /* FX: the focused slot's three settings and its mix */
        fx_knob_turn(fxk(), k - EN_K1, d);
        return;
    }
    changed();
}

/* EDIT: the drum ui.einst's sound (the kick's page, or the snare's or the hat's) */
static void edit_open(void)
{
    ui.page = ui.einst ? PG_PERC : PG_KICK;
    ui.redraw |= RG_FOOT | RG_BLOCKS;
    if (ui.einst)
        ui.pvoice = (uint8_t)(ui.einst - 1u);
    page_say();
}

/* a break change (ALGORITHM): its name at once, the break itself at the next bar. Playing, break_poll waits for
 * the bar's last 16th, mutes the break (it runs on, the clock and the drums too), decodes the new one over pcm_a
 * once the fade is done, and the render swaps it in on the next step: the bar's first. Stopped: at once */
static void break_ask(uint32_t i)
{
    midi_send3(0xC0u, 16u + i, 0u, MO_PC);   /* (a program change out: 16 + the break) */
    set.brk = (uint8_t)i;                /* turning on fast just moves the target */
    brk_next = (int32_t)i;
    set_dirty = 1u;
    app_say(playing_now() ? "NEXT BREAK" : "BREAK", break_name(i));
    ui.redraw |= RG_HEAD;
}

/* GLOBAL's RESET ALL: every setting and pattern to the start, saved (the Bluetooth pairings stay: OBJ_BLE) */
static void reset_all(void)
{
    uint8_t ble_was_off = set.ble_off;
    settings_defaults();
    if (n_breaks > n_synth)
        set.brk = (uint8_t)n_synth;      /* the bank's first break */
    pat_defaults();
    if (ble_was_off)
        plat_ble_enable(1);              /* (Bluetooth MIDI on again, as at the start) */
    break_ask(set.brk);
    settings_apply();
    pat_apply();
    pat_next = -1;
    kmem_defaults();                     /* (the kicks: the eleven again) */
    kmem_keep();
    (void)plat_store_save(OBJ_SETTINGS, &set, sizeof set);
    (void)plat_store_save(OBJ_PAT, &pats, sizeof pats);
    (void)plat_store_save(OBJ_KMEM, &kmems, sizeof kmems);
    pev_defaults();
    (void)plat_store_save(OBJ_PEV, &pevs, sizeof pevs);
    psn_defaults();
    (void)plat_store_save(OBJ_PSN, &psn, sizeof psn);
    set_dirty = 0u;
    app_say("ALL CLEARED", "");
    ui.lobo_t = plat_ms() | 1u;          /* the lobotomy screen (app_frame) */
    draw_lobotomy();
}
static void break_poll(void)
{
    static uint32_t mark;
    static uint8_t muting;
    if (brk_next < 0)
        return;
    if (!muting) {
        brk_status_t st;
        brk_status(&st);
        if (st.playing && st.bar16 >= 0 && st.bar16 != 15)
            return;                      /* playing: not before the bar's last 16th */
        brk_mute(1);
        mark = brk_renders();
        muting = 1u;
        return;
    }
    if (brk_renders() - mark < 2u)       /* the fade out done */
        return;
    brk_swap_break(break_load((uint32_t)brk_next));
    brk_next = -1;
    muting = 0u;
    ui.redraw |= RG_ALL;
}

/* white keys held into a page where they don't play slices: let the engine's loops go */
static void slices_let_go(uint32_t keys)
{
    uint32_t i;
    if (!slices_page())
        return;
    for (i = 0; i < 16u; i++)
        if (keys >> WK[i] & 1u)
            brk_key((int)i, 0);
}

static void input(void)
{
    static uint32_t phys_was;            /* the panel's own keys last frame (MIDI's left out: notes out) */
    uint32_t keys = plat_keys(), btn = plat_buttons(), now = plat_ms(), i, pk = keys ^ phys_was;
    uint32_t kdn, kup, bdn = btn & ~ui.btn;
    int k;
    for (i = 0; i < 27u; i++) {          /* NOTES OUT: the white keys (where they play slices) and the black keys */
        uint32_t b = i < 16u ? WK[i] : BK[i - 16u];
        if (pk >> b & 1u && (i >= 16u || slices_page()))
            midi_send3(keys >> b & 1u ? 0x90u : 0x80u, i < 16u ? MIDI_SLICE0 + i : MIDI_PAD0 + i - 16u,
                       keys >> b & 1u ? 100u : 0u, MO_NOTES);
    }
    phys_was = keys;
    fx_cc_frame();
    for (i = 0; i < 11u; i++)            /* MIDI notes 64..74: the black keys, as if pressed on the panel */
        if ((midi_pad_held | midi_pad_down) >> i & 1u)
            keys |= 1u << BK[i];
    midi_pad_down = 0u;
    kdn = keys & ~ui.keys;
    kup = ui.keys & ~keys;
    if (keys != ui.keys || btn != ui.btn)
        ui.touched = 1u;                 /* (read here too between frames: app_input_only) */
    if (ui.lobo_t) {          /* RESET ALL's screen or the demo up: a press only ends it (app_frame) */
        for (i = 0; i < 16u; i++)        /* (but what is let go is let go: no key loop or pad left on) */
            if (kup >> WK[i] & 1u)
                brk_key((int)i, 0);
        for (i = 0; i < 11u; i++)
            if (kup >> BK[i] & 1u)
                brk_pad((int)i, 0);
        for (k = 0; k < NE; k++)
            if (plat_enc(k))
                ui.touched = 1u;
        ui.home_hold = ui.fx_hold = ui.tap_pend = 0u;
        ui.keys = keys;
        ui.btn = btn;
        return;
    }
    arp_keys(kdn, kup, btn, now);        /* the ARP page's black keys (and the latched ones, any page) */
    for (i = 0; i < 16u; i++) {          /* white keys: slices, or a page's own */
        if (ui.page == PG_TAP) {         /* the TAP page: every white key taps */
            if (kdn >> WK[i] & 1u)
                tap_or_ext(now);
            continue;
        }
        if (ui.page == PG_SONG) {        /* SONGS: a white key a song */
            if (kdn >> WK[i] & 1u)
                song_key(i, now);
            continue;
        }
        if (ui.page == PG_CHAIN) {       /* CHAIN: a white key a place */
            if (kdn >> WK[i] & 1u) {
                chain_place(i, btn >> B_SEL & 1u);
                if (btn & 1u << B_SEL)
                    ui.tap_combo = 1u;
            }
            continue;
        }
        if (ui.page == PG_SEQ) {         /* the SEQ page: a break step to edit, or a drum lane's steps */
            if (kdn >> WK[i] & 1u)
                seq_key(i);
            continue;
        }
        if (kdn >> WK[i] & 1u) {
            if (ui.rec && playing_now())
                rec_slice(i);            /* REC: into the pattern too */
            brk_key((int)i, 1);
            ui.key_focus = (int8_t)i;    /* the engine loops the key pressed last */
            ui.key_since = now;
            ui.key_turned = 0u;
        }
        if (kup >> WK[i] & 1u)
            brk_key((int)i, 0);
    }
    if (ui.key_focus >= 0 && (!slices_page() || !(keys >> WK[ui.key_focus] & 1u))) {
        ui.key_focus = -1;               /* let go: the lowest key still held loops (as in the engine), or none */
        if (slices_page())
            for (i = 16u; i-- > 0u;)
                if (keys >> WK[i] & 1u) {
                    ui.key_focus = (int8_t)i;
                    ui.key_since = now;
                }
    }
    for (i = 0; i < 11u; i++) {          /* black keys: the pads, held; the last one pressed has the screen (ARP: its own) */
        if (kdn >> BK[i] & 1u && ui.page == PG_CHAIN && song_crec) {
            chain_key(i, now);           /* (REC on CHAIN: its pattern written) */
            chain_held |= (uint16_t)(1u << i);   /* (no pad: not played, not recorded, until let go) */
        } else if (kdn >> BK[i] & 1u && ui.page != PG_ARP && btn & 1u << B_SEL && ui.rec) {
            ui.erase |= (uint16_t)(1u << i);   /* SEL + a black key with REC: its pad erased where it is held */
            ui.tap_combo = 1u;           /* (not a tap) */
            app_say("ERASE", pad_title(i));
        } else if (kdn >> BK[i] & 1u && ui.page != PG_ARP) {
            brk_pad((int)i, 1);
            ui.pad_focus = (int8_t)i;
            ui.pad_since = now;
        }
        if (kup >> BK[i] & 1u) {
            if (chain_held >> i & 1u)
                chain_held &= (uint16_t)~(1u << i);
            else if (ui.erase >> i & 1u)
                ui.erase &= (uint16_t)~(1u << i);
            else
                brk_pad((int)i, 0);
        }
    }
    if (ui.pad_focus >= 0 && !(keys >> BK[ui.pad_focus] & 1u)) {   /* let go: another pad still held, or none */
        ui.pad_focus = -1;
        for (i = 0; i < 11u; i++)
            if (keys >> BK[i] & 1u && ui.page != PG_ARP && !((ui.erase | chain_held) >> i & 1u))
                ui.pad_focus = (int8_t)i;
    }
    if (bdn & 1u << B_PLAY) {
        brk_status_t st;
        brk_status(&st);
        if (btn & 1u << B_HOME) {        /* HOME + PLAY: back to bar 1 */
            transport(st.playing, 1);
            app_say("RESET", "");
            ui.home_combo = 1u;          /* (not HOME's next part) */
        } else {
            if (!st.playing)
                chain_start();           /* (its first pattern there before the first step) */
            transport(!st.playing, 0);
        }
        muted = 0u;
    }
    if (bdn & 1u << B_HOME && btn & 1u << B_SEL) {   /* SEL + HOME: SONGS (BREAK KAP FM-1) */
        if (ui.page != PG_SONG)
            slices_let_go(keys);
        ui.page = PG_SONG;
        ui.tap_combo = 1u;
        song_arm = 0u;
        if (set.song && set.song <= SONGS)
            song_sel = (uint8_t)(set.song - 1u);
        ui.redraw |= RG_FOOT | RG_BLOCKS;
        page_say();
    } else if (bdn & 1u << B_HOME) {     /* HOME: PERFORM; again (let go alone), GENERATOR, CHAIN, and back */
        if (ui.page == PG_HOME || ui.page == PG_GEN || ui.page == PG_CHAIN) {
            ui.home_hold = 1u;
            ui.home_combo = 0u;
        } else {
            ui.page = PG_HOME;
            ui.redraw |= RG_FOOT | RG_BLOCKS;
            page_say();
        }
    }
    if (ui.home_hold && !(btn & 1u << B_HOME)) {
        ui.home_hold = 0u;
        if (!ui.home_combo && (ui.page == PG_HOME || ui.page == PG_GEN || ui.page == PG_CHAIN)) {
            if (ui.page == PG_GEN)
                slices_let_go(keys);
            ui.page = ui.page == PG_HOME ? PG_GEN : ui.page == PG_GEN ? PG_CHAIN : PG_HOME;
            ui.redraw |= RG_FOOT | RG_BLOCKS;
            page_say();
        }
    }
    if (bdn & 1u << B_GLO)               /* GLOBAL: MIDI clock and Bluetooth; again, the pitch; again, BT audio */
        global_part(ui.page == PG_GLOBAL ? (ui.gpage + 1u) % GPARTS : 0u);
    if (bdn & 1u << B_EDIT) {            /* EDIT: the drums' sounds, the one edited last; again, the next drum */
        if (ui.page == PG_KICK || ui.page == PG_PERC)
            ui.einst = (uint8_t)((ui.einst + 1u) % NLANES);   /* (KICK SNARE HAT CLAP) */
        edit_open();
    }
    if (bdn & 1u << B_LFO) {             /* LFO: the MIXER (the break, the kick, FX main, FX overlay); again, groove */
        ui.mpage = ui.page == PG_MIX ? (uint8_t)!ui.mpage : 0u;
        ui.page = PG_MIX;
        ui.redraw |= RG_FOOT | RG_BLOCKS;
        page_say();
    }
    if (bdn & 1u << B_ENV) {             /* ENV: TAP TEMPO, the whole screen; again: a tap */
        if (ui.page == PG_TAP)
            tap_or_ext(now);
        else {
            slices_let_go(keys);
            ui.page = PG_TAP;
            ui.redraw |= RG_FOOT | RG_BLOCKS;
            page_say();
        }
    }
    if (bdn & 1u << B_SEQ && btn & 1u << B_SEL) {   /* SEL + SEQ: the pattern into the next one, and on to it */
        pattern_copy();
        ui.tap_combo = 1u;
    } else if (bdn & 1u << B_SEQ) {      /* SEQ: the pattern's steps and lanes; again, the next lane */
        if (ui.page != PG_SEQ)
            slices_let_go(keys);
        else
            ui.seq_lane = (uint8_t)((ui.seq_lane + 1u) % NSEQL);
        ui.page = PG_SEQ;
        ui.redraw |= RG_FOOT | RG_BLOCKS;
        page_say();
    }
    if (bdn & 1u << B_REC && btn & 1u << B_SEL && (ui.page == PG_SONG || ui.page == PG_CHAIN)) {
        if (ui.page == PG_CHAIN)         /* (on CHAIN: the chain; on SONGS: the song shown) */
            chain_clear_key(now);
        else
            song_clear_key(now);
        ui.tap_combo = 1u;
    } else if (bdn & 1u << B_REC && ui.page == PG_CHAIN) {   /* REC on CHAIN: written by the black keys */
        song_crec ^= 1u;
        app_say("CHAIN REC", song_crec ? "ON" : "OFF");
        ui.redraw |= RG_BLOCKS;
    } else if (bdn & 1u << B_REC && btn & 1u << B_SEL) {   /* SEL + REC: clear (on SEQ its lane; else the pattern) */
        seq_clear(ui.page == PG_SEQ);
    } else if (bdn & 1u << B_REC) {      /* REC: record the keys and MIDI notes into the pattern while playing */
        ui.rec ^= 1u;
        app_say("REC", ui.rec ? "ON" : "OFF");
        ui.redraw |= RG_ALL;              /* (the waveform and ZOOM go red while it is on) */
    }
    if (bdn & 1u << B_ARP && btn & 1u << B_SEL) {   /* SEL + ARP: a random pattern (SEL + SAVE takes it back) */
        undo_mark(UNDO_RANDOM);              /* (the generator itself is HOME's second part) */
        brk_randomize();
        pat_read_back();                 /* (into the pattern playing: SAVE keeps it) */
        set_dirty = 1u;
        app_say("RANDOMIZE", "");
        ui.redraw |= RG_BLOCKS;
    } else if (bdn & 1u << B_ARP) {      /* ARP: the black keys' effects; again, the shown key's next part */
        if (ui.page == PG_ARP)
            arp_next_part();
        else {
            ui.page = PG_ARP;
            page_say();
        }
        ui.redraw |= RG_FOOT | RG_BLOCKS;
    }
    if (bdn & 1u << B_FX && key_tuned() >= 0) {   /* FX with a key held: its knobs, loop <-> slice effect */
        ui.key_layer ^= 1u;
        ui.key_turned = 1u;
        app_say("KEY", ui.key_layer ? key_layer_name(key_tuned()) : "LOOP");
        foot_dirty = 1u;
    } else if (bdn & 1u << B_FX && btn & 1u << B_SEL && ui.page == PG_FX) {   /* SEL + FX: the slot bypassed */
        brk_fxslot_t *sl = &set.fx.slot[ui.fx_focus & 3u];
        if (sl->type == FXT_EMPTY)
            app_say("EMPTY", "PRESETS");
        else {
            sl->on ^= 1u;
            app_say(BRK_FXT_NAME[sl->type], sl->on ? "ON" : "BYPASS");
            changed();
        }
        ui.redraw |= RG_FOOT | RG_BLOCKS;
    } else if (bdn & 1u << B_FX) {       /* FX: the chain's page; again (let go alone): the next slot */
        if (ui.page == PG_FX) {
            ui.fx_hold = 1u;
            ui.fx_turned = 0u;
        }
        ui.page = PG_FX;
        page_say();
        ui.redraw |= RG_FOOT | RG_BLOCKS;
    }
    if (ui.fx_hold && !(btn & 1u << B_FX)) {   /* FX let go: alone, the next slot; with ALGORITHM turned, a move */
        ui.fx_hold = 0u;
        if (!ui.fx_turned && ui.page == PG_FX)
            fx_next_part();              /* (an MB COMP: its next part first) */
    }
    if (bdn & 1u << B_SEL && key_tuned() >= 0) {   /* SEL while a key is held: its loop back to the defaults */
        if (ui.key_layer && key_cloud(key_tuned()))
            brk_cloud_defaults(&set.cloud);
        else if (ui.key_layer)
            brk_slicefx_defaults(&set.slx[key_tuned()]);
        else
            brk_keyset_defaults(&set.keys[key_tuned()]);
        ui.key_turned = 1u;
        changed();
        app_say(ui.key_layer ? key_layer_name(key_tuned()) : "KEY", "RESET");
    } else if (bdn & 1u << B_SEL) {      /* a press, if it comes up alone (below) */
        ui.tap_pend = 1u;
        ui.tap_t = now;
        ui.tap_combo = (uint8_t)((btn & ~(1u << B_SEL)) != 0u);   /* (another button already held: a combination) */
    }
    if (ui.tap_pend && (btn & 1u << B_SEL) && (bdn & ~(1u << B_SEL)))
        ui.tap_combo = 1u;               /* another button with SEL held */
    if (ui.help && ((bdn & ~(1u << B_SEL)) || kdn))
        ui.help = 0u;                    /* the card open: any other button or key closes it */
    if (ui.tap_pend && !(btn & 1u << B_SEL)) {   /* SEL up alone: the combinations card, open or closed */
        ui.tap_pend = 0u;
        if (!ui.tap_combo) {
            ui.help ^= 1u;
            ui.help_t = now;
            if (ui.help)
                app_say("SEL", "COMBINATIONS");
        }
    }
    if (bdn & 1u << B_SAVE && btn & 1u << B_SEL)   /* SEL + SAVE: undo (again: redo) */
        undo_swap();
    else if (bdn & 1u << B_SAVE && ui.page == PG_SONG)   /* SAVE on SONGS: the moment into the song shown */
        song_save_key(now);
    else if (bdn & 1u << B_SAVE) {
        kmem_keep();                     /* (the kick playing's changes into KICK n, saved with the rest) */
        psn_take(set.pattern);           /* (the ARP keys as they are: this pattern's) */
        app_say("SAVE", plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0 &&
                        plat_store_save(OBJ_PAT, &pats, sizeof pats) == 0 &&
                        plat_store_save(OBJ_KMEM, &kmems, sizeof kmems) == 0 &&
                        plat_store_save(OBJ_PEV, &pevs, sizeof pevs) == 0 &&
                        plat_store_save(OBJ_PSN, &psn, sizeof psn) == 0 ? "DONE" : "FAILED");
        set_dirty = 0u;
    }
    /* OCT- / OCT+: pitch in semitones, repeating faster while held; both: back to 0 */
    if ((btn & (1u << B_OCTDN | 1u << B_OCTUP)) == (1u << B_OCTDN | 1u << B_OCTUP)) {
        if (bdn & (1u << B_OCTDN | 1u << B_OCTUP) && set.pitch) {
            set.pitch = 0;
            changed();
            app_say("PITCH", "0");
        }
    } else if (btn & (1u << B_OCTDN | 1u << B_OCTUP)) {
        int32_t dir = btn & 1u << B_OCTUP ? 1 : -1;
        if (bdn & (1u << B_OCTDN | 1u << B_OCTUP)) {
            ui.oct_t = now + 400u;
            ui.oct_rep = 0u;
        } else if (now >= ui.oct_t) {
            ui.oct_rep++;
            ui.oct_t = now + (ui.oct_rep < 4u ? 150u : 50u);
        } else
            dir = 0;
        if (dir) {
            set.pitch = (int8_t)clamp(set.pitch + dir, -24, 24);
            changed();
            say_int("PITCH", set.pitch, " ST");
        }
    }
    for (k = 0; k < NE; k++) {
        int32_t dp = plat_enc(k), d = dp;   /* the panel's turn, and CC 20..23's (K1..K4) with it */
        if (k >= EN_K1 && k < EN_K1 + 4) {
            d += midi_enc[k - EN_K1];
            midi_enc[k - EN_K1] = 0;
        }
        if (!d)
            continue;
        mo_quiet = !dp;                  /* (a CC's turn goes nowhere out) */
        cc_sent = 0u;
        ui.touched = 1u;
        if (btn & 1u << B_SEL)
            ui.tap_combo = 1u;           /* (SEL + a knob is no tap) */
        if (ui.fx_hold)
            ui.fx_turned = 1u;           /* (FX + a knob: not the next slot) */
        if (!(btn & 1u << B_SEL))
            ui.help = 0u;                /* (a knob closes the card) */
        if (k == EN_SELECT && ext_active()) {
            char t[16];                  /* the outside clock has the tempo: the SYNC OFFSET, 1 ms (SEL: 10) */
            int32_t o = clamp((int32_t)set.sync_ofs + d * (btn & 1u << B_SEL ? 10 : 1), -300, 100);
            set.sync_ofs = (int16_t)o;
            set_dirty = 1u;
            t[0] = 0;
            int_text(o, t);
            text_cat(t, " MS");
            app_say("OFFSET", t);
            ui.redraw |= RG_BLOCKS;
        } else if (k == EN_SELECT) {     /* tempo: 1 BPM a detent, 0.1 with SEL held */
            set.tempo_x10 = (uint16_t)clamp((int32_t)set.tempo_x10 + d * (btn & 1u << B_SEL ? 1 : 10), 400, 3000);
            changed();
            {
                char t[16];
                tenths_text(set.tempo_x10, t);
                app_say("BPM", t);
            }
        } else if (k == EN_ALGO) {       /* what the page edits; on HOME and the MIXER (and SEL held: anywhere) the break */
            if (ui.page == PG_FX && btn & 1u << B_FX)
                fx_algo(d, 1u);          /* FX held: the slot moves along the chain */
            else if (btn & 1u << B_SEL)
                break_ask((set.brk + (d > 0 ? 1u : n_breaks - 1u)) % n_breaks);
            else if (ui.page == PG_GLOBAL)   /* GLOBAL: its part */
                global_part((ui.gpage + (d > 0 ? 1u : GPARTS - 1u)) % GPARTS);
            else if (ui.page == PG_KICK) {    /* the kick: its part (MIX, each layer and its FX, MACRO, OUT) */
                kick_part_set((kick_part() + (d > 0 ? 1u : KPARTS - 1u)) % KPARTS);
                ui.redraw |= RG_BLOCKS | RG_FOOT;
            } else if (ui.page == PG_SEQ) {   /* SEQ: the lane its keys edit */
                ui.seq_lane = (uint8_t)((ui.seq_lane + (d > 0 ? 1u : NSEQL - 1u)) % NSEQL);
                page_say();
                ui.redraw |= RG_BLOCKS | RG_FOOT;
            } else if (ui.page == PG_PERC) {   /* the snare or the hat: SOUND or SHAPE */
                ui.ppage ^= 1u;
                page_say();
                ui.redraw |= RG_BLOCKS | RG_FOOT;
            } else if (ui.page == PG_FX)
                fx_algo(d, 0u);
            else if (ui.page == PG_ARP)  /* ARP: the black key shown (and edited) */
                arp_select(d);
            else {                     /* the next or previous break */
                break_ask((set.brk + (d > 0 ? 1u : n_breaks - 1u)) % n_breaks);
            }
        } else if (k == EN_PRESET && btn & 1u << B_SEL)
            pattern_pick(d);             /* SEL held: the pattern, on any page */
        else if (k == EN_PRESET && (ui.page == PG_FX || ui.page == PG_ARP))
            fx_type_turn(d);             /* the focused slot's effect (ARP: the shown key's) */
        else if (k == EN_PRESET && ui.page == PG_PERC) {   /* a built-in snare or hat */
            uint8_t *pr = &ui.ppreset[ui.pvoice % NDRUMV];
            if (ui.pvoice % NDRUMV == 0u) {   /* (BREAK KAP: the snare's built-in four, then the breaks' snares) */
                uint32_t n = PERC_PRESETS + SN_COUNT, c = set.snsamp ? PERC_PRESETS + set.snsamp - 1u : *pr;
                c = (c + (d > 0 ? 1u : n - 1u)) % n;
                if (c < PERC_PRESETS) {
                    *pr = (uint8_t)c;
                    set.snsamp = 0u;
                    perc_preset(pv_of(0u), 0u, c);
                } else {
                    float lv = set.perc.v[0].level;
                    perc_preset(pv_of(0u), 0u, 0u);   /* (its SNAP and DRIVE as the 909's, its level kept) */
                    set.perc.v[0].level = lv;
                    set.perc.v[0].drive = 0.0f;
                    snare_sample(c - PERC_PRESETS + 1u);
                }
                app_say("SNARE", c < PERC_PRESETS ? PERC_PRESET_NAME[0][c] : SN_NAME[c - PERC_PRESETS]);
            } else {
                *pr = (uint8_t)((*pr + (d > 0 ? 1u : PERC_PRESETS - 1u)) % PERC_PRESETS);
                perc_preset(pv_of(ui.pvoice), ui.pvoice % NDRUMV, *pr);
                app_say(PERC_VOICE_NAME[ui.pvoice % NDRUMV], PERC_PRESET_NAME[ui.pvoice % NDRUMV][*pr]);
            }
            ui.redraw |= RG_BLOCKS | RG_FOOT;
            changed();
        } else if (k == EN_PRESET && ui.page == PG_KICK) {   /* a built-in kick (its volume kept) */
            kick_pick(d);                /* (LOAF BREAKER's eleven, in its order, with their SYNTH and KICK LAB; as
                                          * K1 on the KICK part) */
        }
        else if (k == EN_PRESET)
            pattern_pick(d);             /* elsewhere: the pattern */
        else if (key_tuned() >= 0)       /* a white key held: K1-K4 tune its loop */
            key_knob_turn(key_tuned(), k - EN_K1, d);
        else if (ui.pad_focus >= 0)      /* a pad held: K1-K4 tune it */
            pad_knob_turn(ui.pad_focus, k - EN_K1, d);
        else
            knob_turn(k, d);
        if (dp && k >= EN_K1 && k < EN_K1 + 4 && !cc_sent)
            midi_k_out((uint32_t)(k - EN_K1), dp);   /* CC OUT: K1..K4 as CC 20..23 */
        mo_quiet = 0u;
    }
    ui.keys = keys;
    ui.btn = btn;
}

/* the panel, and REC's black keys written as they are played: every pass of the loop, not only a frame's (a short tap
 * keeps its place and its length) */
static void input_rec(void)
{
    pfx_play = (uint16_t)(playing_now() ? pev_arp(0u) : 0u);   /* (before input: its pfx_update hears them) */
    input();
    if (ui.rec && playing_now()) {       /* REC: the black keys held, as they are played (when, how long), or erased (seq.c) */
        uint32_t held = 0u, i;
        if (ui.page != PG_ARP)           /* (on ARP the black keys are its effects: written as those) */
            for (i = 0; i < BRK_NPADS; i++)
                held |= (ui.keys >> BK[i] & 1u) << i;
        held &= ~(uint32_t)chain_held;   /* (CHAIN: the keys writing it) */
        held |= (uint32_t)(pfx_held | pfx_latched) << PEV_ARP;
        if (ui.erase)
            rec_pads(0u, ui.erase);      /* (the pads an older firmware wrote by steps, erased too) */
        rec_pev(held, ui.erase);
        rec_key_hold();
    } else
        rec_pev_end();
}
void app_input_only(void) { input_rec(); }

static void leds(void)
{
    static uint8_t after_intro;
    brk_status_t st;
    uint32_t b = 0u, k = 0u, i;
    if (intro_leds(plat_ms())) {         /* the start screen's own (screen.c) */
        after_intro = 1u;
        return;
    }
    if (after_intro) {                   /* (its mid-lit tail let go) */
        after_intro = 0u;
        plat_lights_mid(0u, 0u);
    }
    brk_status(&st);
    if (st.playing)
        b |= 1u << B_PLAY;
    static const uint8_t PAGE_BTN[NPAGES] = {B_HOME, B_HOME, B_FX, B_GLO, B_EDIT, B_LFO, B_SEQ, B_EDIT, B_ENV, B_ARP,
                                              B_HOME, B_HOME};
    b |= 1u << PAGE_BTN[ui.page];
    if (ui.page == PG_CHAIN ? song_crec : ui.rec)
        b |= 1u << B_REC;
    if (set_dirty)
        b |= 1u << B_SAVE;
    if (!slices_page()) {                /* a lane's page: its steps lit, the step playing flipped */
        uint32_t m = ui.page == PG_SONG ? songs_lit() : ui.page == PG_CHAIN ? chain_lit() : keys_lit(&st);
        for (i = 0; i < 16u; i++)
            if (m >> i & 1u)
                k |= 1u << WK[i];
    } else if (st.slice >= 0 && st.slice < 16)
        k |= 1u << WK[st.slice];
    for (i = 0; i < 11u; i++)            /* (ARP: the keys' effects on) */
        if ((ui.page == PG_ARP ? pfx_on() : st.pads) >> i & 1u)
            k |= 1u << BK[i];
    plat_glow(1);
    plat_leds(b, k);
}

/* ------------------------------------------------------------ slicer view --- */
static void knob_value(int i, char *t)  /* the page's knob i (0..3), as shown under its name */
{
    t[0] = 0;
    if (ui.page == PG_ARP) {
        fx_value(fxk(), i, t);
        return;
    }
    if (ui.page == PG_SONG) {            /* SONGS: K1 the song shown */
        if (i == 0)
            int_text((int32_t)song_sel + 1, t);
        return;
    }
    if (ui.page == PG_CHAIN) {
        uint32_t e = chain_sel;
        if (i == 0)
            int_text((int32_t)e + 1, t);
        else if (i == 3)
            text_cat(t, set.chain_on ? "ON" : "OFF");
        else if (e >= set.chain_n)
            text_cat(t, "-");
        else {
            text_cat(t, i == 1 ? "P" : "X");
            int_text((int32_t)(i == 1 ? CH_PAT(e) + 1u : CH_ROUNDS(e)), t + 1);
        }
        return;
    }
    if (ui.page == PG_TAP) {
        if (i < 2)
            tenths_text(set.tempo_x10, t);
        else if (i == 2)
            text_cat(t, "L / R");
        else if (set.click) {
            int_text(set.click, t);
            text_cat(t, "%");
        } else
            text_cat(t, "OFF");
        return;
    }
    if (ui.page == PG_GLOBAL) {
        global_value(i, t);
        return;
    }
    if (ui.page == PG_KICK) {
        kick_value(i, t);
        return;
    }
    if (ui.page == PG_SEQ) {
        seq_value(i, t);
        return;
    }
    if (ui.page == PG_PERC) {
        perc_value(i, t);
        return;
    }
    if (ui.page == PG_MIX) {
        mix_value(ui.mpage, i, t);
        return;
    }
    if (ui.page == PG_HOME) {
        if (i == 0) {
            if (!set.gate || set.gate >= 100u)
                text_cat(t, "OFF");
            else {
                int_text(set.gate, t);
                text_cat(t, "%");
            }
        } else if (i == 1) {
            int32_t v = (int32_t)(set.fx.dj * 100.0f);
            if (v > -2 && v < 2)
                text_cat(t, "OFF");
            else {
                text_cat(t, v < 0 ? "LP " : "HP ");
                int_text(v < 0 ? -v : v, t + 3);
            }
        } else {
            int_text((int32_t)((i == 2 ? set.fx.wet : set.gen.complexity) * 100.0f + (i == 2 ? 0.5f : 0.0f)), t);
            text_cat(t, "%");
        }
    } else if (ui.page == PG_GEN) {
        float v = i == 0 ? set.gen.complexity : i == 1 ? set.gen.anchor : i == 2 ? set.gen.roll : set.gen.fill;
        int_text((int32_t)(v * 100.0f), t);
        text_cat(t, "%");
    } else
        fx_value(fxk(), i, t);
}

/* the tab bar under the header: the button's name, then the page's parts as tabs (the one you are on lit: the
 * button again, or ALGORITHM, goes to the next); EDIT and FX also name the part edited, "< SUB FX >" */
static int32_t tab(int32_t x, const char *s, int on)
{
    int32_t w = text_w(&FONT_T, s) + 8;
    cv_rect(x, 0, w, 13, on ? C_HI : C_BLOCK);
    cv_text(x + 4, 1, &FONT_T, s, on ? C_BLACK : C_GRAY);
    return x + w + 3;
}
/* the pages' buttons as printed, GLOBAL's parts, SEQ's lanes: for the tabs and the header (page_say) */
static const char *const BTN[NPAGES] = {"HOME", "HOME", "FX", "GLO", "EDIT", "LFO", "SEQ", "EDIT", "ENV", "ARP",
                                        "SEL+HOME", "HOME"};
static const char *const GPART[GPARTS] = {"MIDI", "PITCH", "BT AUDIO", "CHANNEL"};
static const char *const SEQL[NSEQL] = {"1-16", "17-32", "KICK", "SNARE", "HAT", "CLAP"};
static void draw_tabs(void)
{
    uint32_t i;
    int32_t x;
    char part[20];
    part[0] = 0;
    cv_begin(240, 14, C_BLACK);
    x = cv_text(4, 1, &FONT_T, BTN[ui.page % NPAGES], C_WHITE) + 6;
    if (ui.page == PG_HOME || ui.page == PG_GEN || ui.page == PG_CHAIN) {   /* HOME: PERFORM, GENERATOR, CHAIN */
        x = tab(x, "PERFORM", ui.page == PG_HOME);
        x = tab(x, "GENERATOR", ui.page == PG_GEN);
        tab(x, "CHAIN", ui.page == PG_CHAIN);
    }
    else if (ui.page == PG_TAP)
        tab(x, "TAP TEMPO", 1);
    else if (ui.page == PG_SONG)
        tab(x, "SONGS", 1);
    else if (ui.page == PG_ARP) {        /* the key shown, "< FILTER MORE >" */
        char pn[8] = "PAD ";
        int_text((int32_t)pfx_sel + 1, pn + 4);
        tab(x, pn, 1);
        text_cat(part, BRK_FXT_NAME[usl(fxk())->type % BRK_NFXT]);
        if (FXPG) {
            text_cat(part, " ");
            text_cat(part, fx_part_name());
        }
    }
    else if (ui.page == PG_GLOBAL)
        for (i = 0; i < GPARTS; i++)
            x = tab(x, GPART[i], i == ui.gpage);
    else if (ui.page == PG_MIX) {
        x = tab(x, "LEVELS", !ui.mpage);
        tab(x, "GROOVE", ui.mpage);
    } else if (ui.page == PG_SEQ)
        for (i = 0; i < NSEQL; i++)
            x = tab(x, SEQL[i], i == ui.seq_lane);
    else if (ui.page == PG_FX) {
        for (i = 0; i < BRK_FX_SLOTS; i++)
            x = tab(x, SLOT_NUM[i], i == (ui.fx_focus & 3u));
        text_cat(part, BRK_FXT_NAME[set.fx.slot[ui.fx_focus & 3u].type]);
        if (FXPG) {                /* "< MB COMP X-OVER >", "< FILTER MOD >" */
            text_cat(part, " ");
            text_cat(part, fx_part_name());
        }
    } else {                             /* EDIT: the drum, and its part */
        for (i = 0; i < NLANES; i++)
            x = tab(x, LANE_NAME[i], i == ui.einst);   /* (KICK SNARE HAT CLAP) */
        if (ui.page == PG_KICK)
            kick_part_name(kick_part(), part);
        else
            text_cat(part, ui.ppage ? "SHAPE" : "SOUND");
    }
    if (part[0]) {                       /* "< PART >": ALGORITHM turns it */
        char t[24] = "< ";
        text_cat(t, part);
        text_cat(t, " >");
        cv_text(236 - text_w(&FONT_T, t), 1, &FONT_T, t, C_HI);
    }
    cv_blit(0, 30);                      /* (right under the header, on every page) */
}

/* the header, when a page opens or turns to another part: the button as printed and the part as its tab shows it
 * ("GLO PITCH", "EDIT KICK SUB FX", "FX SLOT 2 TREMOLO", "SEQ HAT", "ENV TAP TEMPO") */
static void page_say(void)
{
    char t[24];
    t[0] = 0;
    switch (ui.page) {
    case PG_HOME: text_cat(t, "PERFORM"); break;
    case PG_GEN: text_cat(t, "GENERATOR"); break;
    case PG_GLOBAL: text_cat(t, GPART[ui.gpage % GPARTS]); break;
    case PG_MIX: text_cat(t, ui.mpage ? "GROOVE" : "LEVELS"); break;
    case PG_SEQ: text_cat(t, SEQL[ui.seq_lane % NSEQL]); break;
    case PG_TAP: text_cat(t, "TAP TEMPO"); break;
    case PG_SONG: text_cat(t, "SONGS"); break;
    case PG_CHAIN: text_cat(t, "CHAIN"); break;
    case PG_ARP:
        text_cat(t, "PAD ");
        int_text((int32_t)pfx_sel + 1, t + 4);
        text_cat(t, " ");
        text_cat(t, BRK_FXT_NAME[usl(fxk())->type % BRK_NFXT]);
        if (FXPG) {
            text_cat(t, " ");
            text_cat(t, fx_part_name());
        }
        break;
    case PG_FX:
        text_cat(t, "SLOT ");
        int_text((int32_t)(ui.fx_focus & 3u) + 1, t + 5);
        text_cat(t, " ");
        text_cat(t, BRK_FXT_NAME[set.fx.slot[ui.fx_focus & 3u].type]);
        if (FXPG) {
            text_cat(t, " ");
            text_cat(t, fx_part_name());
        }
        break;
    case PG_KICK:
        text_cat(t, "KICK ");
        kick_part_name(kick_part(), t);
        break;
    default:
        text_cat(t, PERC_VOICE_NAME[ui.pvoice % NDRUMV]);
        text_cat(t, ui.ppage ? " SHAPE" : " SOUND");
        break;
    }
    app_say(BTN[ui.page % NPAGES], t);
}

/* SEL held alone: its combinations, on the strip (FX page: its own two) */
static void draw_help(void)
{
    static const char *const L[8][2] = {{"+ ALGO", "BREAK"}, {"+ PRESETS", "PATTERN"},
                                        {"+ REC", "CLEAR PATTERN"}, {"+ ARP", "RANDOM PATTERN"},
                                        {"+ SEQ", "COPY TO NEXT"}, {"+ HOME", "SONGS"},
                                        {"+ SAVE", "UNDO / REDO"}, {"KEY + SEL", "RESET THE KEY"}};
    uint32_t i, band;
    for (band = 0; band < 2u; band++) {
        cv_begin(240, 52, C_BLACK);
        for (i = band * 4u; i < band * 4u + 4u; i++) {
            const char *a = L[i][0], *b = L[i][1];
            if (i == 2u && ui.page == PG_SEQ)
                b = "CLEAR LANE";
            if (i == 2u && ui.page == PG_SONG)
                b = "CLEAR SONG";
            if (ui.page == PG_CHAIN && (i == 2u || i == 7u)) {
                a = i == 2u ? "+ REC" : "+ WHITE KEY";
                b = i == 2u ? "CLEAR CHAIN" : "TAKE IT OUT";
            }
            if (ui.page == PG_ARP && i == 7u) {
                a = "+ BLACK KEY";
                b = "HOLD ITS EFFECT";
            }
            if (ui.page == PG_FX && (i == 4u || i == 5u)) {
                a = i == 4u ? "+ FX" : "FX + ALGO";
                b = i == 4u ? "BYPASS SLOT" : "MOVE SLOT";
            }
            cv_text(10, (int32_t)(i % 4u) * 13, &FONT_XS, a, C_HI);
            cv_text(104, (int32_t)(i % 4u) * 13, &FONT_XS, b, C_WHITE);
        }
        cv_blit(0, 88u + band * 52u);
    }
}

/* knob i's name, and its value into t, as the foot shows them (0: no knob there) */
static const char *foot_knob(uint32_t i, char *t)
{
    static const char *const KN[NPAGES][4] = {{"GATE", "FILTER", "FX", "CMPLX"},
                                              {"CMPLX", "ANCHOR", "ROLL", "FILL"},
                                              {"P1", "P2", "P3", "MIX"},
                                              {"CLOCK IN", "CLOCK OUT", "BLUETOOTH", "MIDI TO"},
                                              {"", "", "", ""},
                                              {"BREAK", "KICK", "PERC", "FX"},
                                              {"SLICE", "PITCH", "HITS", "REVERSE"},
                                              {"", "", "", ""},
                                              {"TEMPO", "FINE", "HALF / X2", "CLICK"},
                                              {"P1", "P2", "P3", "MIX"},
                                              {"SONG", "", "", ""},
                                              {"PLACE", "PATTERN", "LOOPS", "CHAIN"}};
    static const char *const KN_PITCH[4] = {"PITCH", "GRAIN", "SNAP", "RESET ALL"};
    static const char *const KN_GROOVE[4] = {"SWING", "DRUMS", "", ""};
    static const char *const KN_BTA[4] = {"BT AUDIO", "DEVICE", "SCAN", "CONNECT"};
    static const char *const KN_CHAN[4] = {"CHANNEL", "NOTES OUT", "CC OUT", "PC OUT"};
    static const char *const KN_LANE[4] = {"FILL", "ROTATE", "CLR / 4X4", "COPY"};
    const char *name = ui.page == PG_GLOBAL && ui.gpage == 3u ? KN_CHAN[i]
                       : ui.page == PG_GLOBAL && ui.gpage == 2u ? KN_BTA[i] : ui.page == PG_GLOBAL && ui.gpage
                       ? KN_PITCH[i] : ui.page == PG_MIX && ui.mpage
                       ? KN_GROOVE[i] : KN[ui.page][i];
    t[0] = 0;
    if (ui.shown >= 100) {               /* a white key held: its loop, or its slice's effect */
        if (ui.key_layer)
            slx_knob_value(ui.shown - 100, (int)i, t);
        else
            key_knob_value(ui.shown - 100, (int)i, t);
        return key_knobs(ui.shown - 100)[i];
    }
    if (ui.shown >= 0) {                 /* a pad held: its own settings */
        name = pad_knob_name(ui.shown, (int)i);
        if (!name)
            return 0;
        if (ui.shown == PAD_DUB && delay_slot() >= 0)
            name = fx_param_name((uint32_t)delay_slot(), (int)i);   /* (TIME FEEDBK TONE SEND) */
        pad_knob_value(ui.shown, (int)i, t);
        return name;
    }
    if (ui.page == PG_FX || ui.page == PG_ARP)   /* the focused slot's effect: its settings, then MIX */
        name = fx_param_name(fxk(), (int)i);
    else if (ui.page == PG_KICK)
        name = kick_knob_name((int)i);
    else if (ui.page == PG_PERC)
        name = PERC_KNOB[ui.pvoice % NDRUMV][ui.ppage][i];
    else if (ui.page == PG_SEQ && ui.seq_lane >= SL_KICK)
        name = KN_LANE[i];
    knob_value((int)i, t);
    return name;
}

/* the foot: the pads, then the page and its knobs with their values */
static void draw_foot(const brk_status_t *st)
{
    uint32_t i;
    char t[16];
    draw_tabs();
    cv_begin(240, 48, C_BLACK);
    for (i = 0; i < 11u; i++) {          /* the pads; on ARP the keys' effects (latched: amber below, shown: white) */
        int arp = ui.page == PG_ARP, on = arp ? (int)(pfx_on() >> i & 1u) : (int)(st->pads >> i & 1u);
        const char *nm = arp ? pfx_short(i) : PAD_NAME[i];
        int32_t x = 2 + (int32_t)i * 21;
        cv_rect(x, 0, 20, 14, on ? C_HI : C_BLOCK);
        cv_text(x + (20 - text_w(&FONT_T, nm)) / 2, 1, &FONT_T, nm, on ? C_BLACK : arp && i == pfx_sel ? C_WHITE : C_GRAY);
        if (arp && pfx_latched >> i & 1u)
            cv_rect(x, 12, 20, 2, C_AMB);
        else if (arp && i == pfx_sel)
            cv_rect(x, 12, 20, 2, C_WHITE);
    }
    for (i = 0; i < 4u; i++) {
        const char *name = foot_knob(i, t);
        if (!name)
            continue;
        cv_text(4 + (int32_t)i * 60, 18, &FONT_T, name, ui.shown >= 0 ? C_HI : ui.page == PG_FX || ui.page == PG_ARP
                ? (usl(fxk())->on ? C_HI : C_DIM) : C_GRAY);
        cv_text(4 + (int32_t)i * 60, 30, &FONT_XS, t, C_WHITE);
    }
    cv_blit(0, 192);
}

/* the screen reader (fm1-reader; fm1-base's announce.c sends it, the words file says it: words.tsv). Messages go
 * through app_say (a run of them, a knob turning, said once it settles); here, what the screen is: a new page,
 * part, key or pad held, or the SEL card (when it settles), everything on WHERE, and play / stop */
/* sp_buf: the text being built. It shares the demo's stars (pool RAM is short): speak() never runs while the demo
 * does, and the text is copied away (sent, or into announce.c's ann_later) before speak() returns */
#define sp_buf ((char *)&demo_sky)
typedef char sp_buf_fits[sizeof demo_sky >= ANN_MAX + 1u ? 1 : -1];
static void sp_cat(const char *s)
{
    uint32_t n = 0;
    while (sp_buf[n])
        n++;
    while (*s && n < ANN_MAX)
        sp_buf[n++] = *s++;
    sp_buf[n] = 0;
}
static void screen_text(int all)         /* into sp_buf: the screen's name, its knobs; all: the transport too */
{
    static const char *const SELC[8] = {"ALGO BREAK", "PRESETS PATTERN", "REC CLEAR PATTERN", "ARP RANDOM PATTERN",
                                        "SAVE UNDO OR REDO", "SELECT FINE TEMPO", "KEY RESETS THE KEY", ""};
    uint32_t i;
    char t[24];
    sp_buf[0] = 0;
    if (ui.help) {                       /* SEL alone: its combinations */
        sp_cat("SEL BUTTON COMBINATIONS: SEL WITH");
        for (i = 0; SELC[i][0]; i++) {
            sp_cat(i ? ", " : " ");
            sp_cat(SELC[i]);
        }
        sp_cat(".");
        return;
    }
    if (ui.shown >= 100) {
        sp_cat("KEY ");
        int_text(ui.shown - 99, t);
        sp_cat(t);
        sp_cat(!ui.key_layer ? " LOOP" : key_cloud(ui.shown - 100) ? " CLOUD" : " SLICE EFFECT");
    } else if (ui.shown >= 0) {
        sp_cat(PAD_NAME[ui.shown % BRK_NPADS]);
        sp_cat(" PAD");
    } else {
        page_say();                      /* (its header message: the button and the part) */
        sp_cat(ui.msg[0]);
        sp_cat(" ");
        sp_cat(ui.msg[1]);
    }
    for (i = 0; i < 4u; i++) {
        const char *n = foot_knob(i, t);
        if (n && n[0]) {
            sp_cat(". ");
            sp_cat(n);
            sp_cat(" ");
            sp_cat(t[0] ? t : "-");
        }
    }
    if (all) {                           /* WHERE: the break, the pattern, the tempo, playing or not */
        const brk_break_t *b = brk_get_break();
        sp_cat(". ");
        sp_cat(b ? b->name : "");
        sp_cat(". PATTERN ");
        int_text(set.pattern + 1, t);
        sp_cat(t);
        sp_cat(". ");
        tenths_text(set.tempo_x10, t);
        sp_cat(t);
        sp_cat(" BPM. ");
        sp_cat(playing_now() ? "PLAYING" : "STOPPED");
    }
    sp_cat(".");
}
static void speak(uint32_t now)
{
    static uint32_t ctx_was, play_was;
    static int32_t shown_was = -1;
    uint32_t ctx, play = (uint32_t)playing_now();
    if (ann_on() && !ui.intro) {
        ctx = ui.page | ui.gpage << 4 | ui.mpage << 6 | ui.seq_lane << 7 | ui.fx_focus << 10 | (uint32_t)FXPG << 13 |
              pfx_sel << 15 | ui.einst << 19 | ui.ppage << 21 | ui.help << 26 | ui.key_layer << 27;
        ctx = ctx * 37u + kick_part();   /* (17 parts: their own) */
        ctx = ctx * 31u + (uint32_t)(ui.shown + 1);
        if (ann_where()) {
            screen_text(1);
            ann_say(sp_buf, 0, ANN_NOW);
        } else if (ctx != ctx_was && !(ui.shown < 0 && shown_was >= 0 && ctx - (uint32_t)(ui.shown + 1) ==
                                       ctx_was - (uint32_t)(shown_was + 1))) {   /* (a key or pad let go: quiet) */
            screen_text(0);
            ann_later(sp_buf, ANN_NOW, 200u, now);
        } else if (play != play_was)
            ann_say(play ? "PLAY" : "STOP", 0, ANN_NOW);
        ctx_was = ctx;
        play_was = play;
        shown_was = ui.shown;
    }
    ann_tick(now);
}

void app_ui_init(void)
{
    pal[0] = RGB(58, 36, 12);            /* the lo-fi LCD (PRD A-80): the neutral steps warm too, all amber */
    pal[1] = RGB(112, 70, 24);
    pal[2] = RGB(176, 114, 42);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.last_step = ui.last_slice = -2;
    ui.intro = 1u;                       /* the start screen first */
    ui.intro_t0 = plat_ms();
    ui.idle_t = ui.intro_t0;
    ui.intro_drawn = 0u;
    ui.touched = 0u;
    ui.pad_focus = ui.key_focus = -1;
    ui.shown = -1;
    ui.zpad = -1;
    ui.redraw = RG_HEAD;
}

void app_frame(void)
{
    brk_status_t st;
    const brk_break_t *b;
    uint32_t now = plat_ms(), hdr;
    input_rec();
    break_poll();
    brk_padev(pevs.iv[set.pattern % NPAT], pevs.n[set.pattern % NPAT], pat_len());
    speak(now);                          /* (the screen reader: what this frame's input changed) */
    if (ui.touched)                      /* (the time itself: "now | 1" was a millisecond ahead half the time, and
                                          * now - idle_t then wrapped round to the demo at once) */
        ui.idle_t = now;
    leds();
    if (ui.intro) {                      /* any key or button opens the slicer (PLAY also starts the break) */
        if (ui.touched || now - ui.intro_t0 > 16u * INTRO_STEP + INTRO_HOLD)
            intro_end();
        else {
            intro_draw(now);
            return;
        }
    }
    if (ui.page != ui.drawn_page && (full_page(ui.page) || full_page(ui.drawn_page))) {   /* into or out of a page
                                                                          * without the waveform: the whole screen */
        lcd_fill(0, 44, 240, 148, C_BLACK);
        ui.redraw = RG_ALL;
    }
    ui.drawn_page = ui.page;
    if (ui.page == PG_TAP && now - ui.panel_drawn >= 40u)   /* TAP: the metronome swings, ~25 times a second */
        ui.redraw |= RG_BLOCKS;
    if (ui.ntaps && now - ui.taps[(ui.ntaps - 1u) % TAPS] > 2000u) {   /* a pause: the run is over */
        ui.ntaps = 0u;
        ui.redraw |= ui.page == PG_TAP ? RG_BLOCKS : 0;
    }
    if (ui.lobo_t) {                     /* RESET ALL's screen: 3 s, or until a key or button (after its own turn) */
        if (now - ui.lobo_t > 3000u || (ui.touched && now - ui.lobo_t > 500u)) {
            ui.lobo_t = 0u;
            lcd_fill(0, 0, 240, 240, C_BLACK);
            ui.redraw = RG_ALL;
        } else {
            ui.touched = 0u;
            return;
        }
    }
    ui.touched = 0u;
    ch_bta_poll(now);
    brk_status(&st);
    b = brk_get_break();
    chain_tick(&st);                     /* (the CHAIN, song.c: its next pattern asked) */
    if (ui.page != PG_CHAIN)
        song_crec = 0u;
    if (song_next >= 0 && (!st.playing || (st.step >= 0 && (uint32_t)st.step + 1u >= pat_len()))) {
        int32_t sn = song_next;          /* a song asked while playing: in for the loop's next round */
        song_next = -1;
        if (song_load((uint32_t)sn) == 0)
            say_int("SONG", sn + 1, "");
        ui.redraw |= RG_ALL;
    }
    if (pat_next >= 0 && (!st.playing || (st.step >= 0 && (uint32_t)st.step + 1u >= pat_len()) ||
                          (pat_bar && (st.step & 15) == 15))) {   /* the pattern picked: in for the loop's next round,
                                          * its last step playing (a program change's: for the next bar, as its first) */
        if (pat_bar && st.playing && (uint32_t)st.step + 1u < pat_len())
            brk_other_bar();
        pat_switch((uint32_t)pat_next);  /* (the one left keeps its ARP keys as they were; the new one's back) */
    }
    if (st.step != ui.last_step || st.slice != ui.last_slice) {   /* the playhead moved */
        ui.last_step = st.step;
        ui.last_slice = st.slice;
        ui.redraw |= RG_WAVE | RG_BLOCKS;
    }
    if (ui.keys != ui.last_keys) {
        ui.last_keys = ui.keys;
        ui.redraw |= RG_BLOCKS;
    }
    if (ui.page == PG_GLOBAL && now - ui.panel_drawn >= 200u)   /* the GLOBAL page's panel: five times a second */
        ui.redraw |= RG_BLOCKS;
    if (ui.page == PG_MIX && now - ui.mix_drawn >= 33u)   /* the MIXER's meters: about 30 times a second */
        ui.redraw |= RG_BLOCKS;
    brk_fx_watch(ui.page == PG_FX || ui.page == PG_ARP ? eng_slot(fxk()) : BRK_FX_ALL);   /* (the engine meters it alone) */
    {                                    /* ARP: a key on or let go, a voice quiet: its view and the foot */
        static uint32_t pfx_seen;
        uint32_t pv = pfx_on() | brk_fx_pad_busy() << 16 | (uint32_t)(eng_slot(fxk()) < BRK_FX_ALL) << 24;
        if (pv != pfx_seen && ui.page == PG_ARP)
            ui.redraw |= RG_BLOCKS | RG_FOOT;
        pfx_seen = pv;
    }
    {                                    /* the overload guard shed a slot: say so */
        static uint32_t shed_seen;
        uint32_t sh = brk_fx_shed();
        if (sh > shed_seen)
            app_warn("OVERLOAD", "FX SLOT BYPASSED");
        shed_seen = sh;
    }
    if ((ui.page == PG_FX || ui.page == PG_ARP) && usl(fxk())->type != FXT_EMPTY && now - ui.panel_drawn >= 66u)
        ui.redraw |= RG_BLOCKS;          /* an effect focused: its picture and meters, about 15 times a second */
    if (foot_dirty) {
        foot_dirty = 0u;
        ui.redraw |= RG_FOOT;
    }
    {                                    /* the strip: a held key's loop, a held pad's animation, or the blocks */
        int16_t want = -1;
        int kt = key_tuned();
        if (ui.help)                     /* SEL held: its combinations */
            want = -2;
        else if (kt >= 0 && (ui.key_turned || now - ui.key_since >= KEY_SHOW_MS))
            want = (int16_t)(100 + kt);
        else if (ui.pad_focus >= 0)
            want = ui.pad_focus;
        if (want != ui.shown) {
            int zw = ui.shown >= 0, zn = want >= 0;   /* ZOOM: a pad's (pads.c) or a white key's (keys.c) */
            if (zw && !zn) {        /* it ends: everything drawn again */
                lcd_fill(0, 0, 240, 240, C_BLACK);
                ui.redraw |= RG_ALL;
            } else if (((want >= 0) != (ui.shown >= 0) || want < -1 || ui.shown < -1))
                lcd_fill(0, 86, 240, 106, C_BLACK);
            if (zn && !zw)
                ui.zpad = -1;
            ui.shown = want;
            ui.redraw |= RG_FOOT | (want != -1 ? RG_FX : RG_BLOCKS);
        }
    }
    if (ui.shown != -1) {                /* the animation runs at about 30 frames a second (the help card stays) */
        if (ui.shown == PAD_TAPESTOP)
            ui.reel += 0.06f * st.tape;
        if (ui.shown >= 0 && now - ui.fx_drawn >= 33u)
            ui.redraw |= RG_FX;
        ui.redraw &= ~(uint8_t)RG_BLOCKS;
    }
    if (st.pads != ui.last_pads) {
        ui.last_pads = st.pads;
        ui.redraw |= RG_FOOT;
    }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0u;
        ui.redraw |= RG_HEAD;
    }
    /* the header's own state: playing, the tempo, the break */
    hdr = (uint32_t)st.playing | (uint32_t)set.tempo_x10 << 1 | (uint32_t)set.brk << 13 | (b ? 1u : 0u) << 20 |
          (uint32_t)ext_active() << 21 | (uint32_t)set.pattern << 22 | (uint32_t)ui.rec << 26 |
          (uint32_t)(pat_next >= 0) << 27;
    {                                    /* the battery's level: its own bit, so a change redraws the header */
        int32_t batt = plat_battery();
        if (batt != ui.last_batt) {
            ui.last_batt = (int8_t)batt;
            ui.redraw |= RG_HEAD;
        }
    }
    if (hdr != ui.last_hdr) {
        ui.last_hdr = hdr;
        ui.redraw |= RG_HEAD | (ui.page == PG_TAP ? RG_BLOCKS : 0);
    }
    if (ui.shown >= 0) {                 /* a pad or a white key held: ZOOM has the whole screen, ~20 times a second */
        if (ui.redraw & RG_FX && (ui.zpad != ui.shown || now - ui.fx_drawn >= 45u)) {
            if (ui.shown >= 100)
                draw_kzoom(ui.shown - 100, &st, now);
            else
                draw_zoom(ui.shown, &st, now);
            ui.fx_drawn = now;
        }
        ui.redraw = 0u;
        return;
    }
    if (ui.redraw & RG_HEAD)
        draw_head(&st, b, now);
    if (ui.meter_x > 0 && now - ui.meter_drawn >= 33u) {   /* the level meter, about 30 times a second */
        draw_meter();
        ui.meter_drawn = now;
    }
    if (!ui.redraw)
        return;
    if (ui.redraw & RG_WAVE && !full_page(ui.page))
        draw_wave(&st, b);
    if (ui.redraw & RG_FX) {
        if (ui.shown >= 100)
            draw_key(ui.shown - 100, &st, now);
        else
            draw_help();
        ui.fx_drawn = now;
    }
    if (ui.redraw & RG_BLOCKS) {
        if (ui.page == PG_ARP) {
            draw_chain();                /* the shown key's effect, as the FX page draws a slot */
            ui.panel_drawn = now;
        } else if (ui.page == PG_TAP) {
            draw_tap(&st, now, (ui.redraw & RG_ALL) == RG_ALL);
            ui.panel_drawn = now;
        } else if (ui.page == PG_SONG) {
            draw_songs();
            ui.panel_drawn = now;
        } else if (ui.page == PG_CHAIN) {
            draw_chain_page(&st);
            ui.panel_drawn = now;
        } else if (ui.page == PG_SEQ)
            draw_seq(&st);
        else if (ui.page == PG_PERC)
            draw_perc(&st);
        else if (ui.page == PG_GLOBAL) {
            draw_global(&st);
            ui.panel_drawn = now;
        } else if (ui.page == PG_FX) {
            draw_chain();
            ui.panel_drawn = now;
        } else if (ui.page == PG_KICK)
            draw_kick(&st);
        else if (ui.page == PG_MIX) {
            draw_mixer();
            ui.mix_drawn = now;
        } else
            draw_blocks(&st, ui.keys);
    }
    if (ui.redraw & RG_FOOT)
        draw_foot(&st);
    ui.redraw = 0u;
}

/* the break manager (the site's breaks/ page; PRD A-60): the custom break over USB SysEx, F0 7D 43 48 CMD DATA F7
 * (7D: non-commercial; "CH"), DATA 7-bit packed (each 7 bytes after a byte of their top bits). Answers: F0 7D 43 48
 * 0x40|CMD CODE DATA F7, CODE 0 done, 1 playing (stop first), 2 too big or out of place, 3 flash, 4 the break as
 * written doesn't check. Commands: 1 INFO -> {version 1, playing, present, sectors, capacity u32, size u32};
 * 2 BEGIN {size u32}: the sectors erased, the custom break gone; 3 DATA {offset u32 (16 on: the header comes last),
 * bytes}; 4 COMMIT {the 16-byte header}: written last, the break checked and loaded; 5 READ {offset u32, count u32
 * (256 at most)} -> {offset u32, bytes}; 6 DELETE. Writes only while stopped (they stall the sound). The scratch is the
 * demo's stars (the demo ends) */
static uint32_t cu_size;                 /* the bytes BEGIN made room for */
static uint32_t pack7(const uint8_t *s, uint32_t n, uint8_t *d)
{
    uint32_t i, k = 0, j;
    for (i = 0; i < n; i += 7u) {
        uint32_t hi = k++;
        d[hi] = 0;
        for (j = 0; j < 7u && i + j < n; j++) {
            d[hi] |= (uint8_t)((s[i + j] >> 7) << j);
            d[k++] = s[i + j] & 0x7Fu;
        }
    }
    return k;
}
static uint32_t unpack7(const uint8_t *s, uint32_t n, uint8_t *d)
{
    uint32_t i, k = 0, j;
    for (i = 0; i < n; i += 8u)
        for (j = 1; j < 8u && i + j < n; j++)
            d[k++] = (uint8_t)(s[i + j] | ((s[i] >> (j - 1u)) & 1u) << 7);
    return k;
}
static void cu_reply(uint32_t cmd, uint32_t code, const uint8_t *d, uint32_t n)
{
    uint8_t *f = (uint8_t *)&demo_sky;
    uint32_t k;
    f[0] = 0xF0;
    f[1] = 0x7D;
    f[2] = 0x43;
    f[3] = 0x48;
    f[4] = (uint8_t)(0x40u | cmd);
    f[5] = (uint8_t)code;
    k = 6u + pack7(d, n, f + 6);
    f[k++] = 0xF7;
    (void)plat_sysex_send(f, k);
}
static uint32_t sx_rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
/* STATUS (cmd 7, BREAK KAP PADS's screen: asked some 20 times a second): what plays, as 38 bytes in the reply 0x47 (its
 * own buffer, nothing of the demo's scratch; the demo and the scene left as they are). 0 version 1, 1 playing, 2-3 the
 * tempo x10, 4 the page, 5 the break, 6 the breaks, 7 the pattern, 8 the step (low byte), 9 its place in the bar (-1
 * none), 10 the slice sounding (-1), 11 the white key looping (-1), 12-15 the pads (bit PAD_*), 16 the tape's speed, 17
 * the gate (0..255), 18 the roll's rate, 19 how far into the step (0..255), 20-31 the break's name, 32-37 the drum lanes
 * now (kick, snare, hat: a bit a step of the bar) */
static void status_send(uint32_t to)     /* to: 0 USB (the SysEx path), else the Bluetooth link(s) asking */
{
    brk_status_t st;
    uint8_t d[38], f[56];
    const char *nm = break_name(set.brk);
    uint32_t i, k;
    brk_status(&st);
    d[0] = 1u;
    d[1] = st.playing;
    d[2] = (uint8_t)(set.tempo_x10 & 0xFFu);
    d[3] = (uint8_t)(set.tempo_x10 >> 8);
    d[4] = (uint8_t)ui.page;
    d[5] = set.brk;
    d[6] = (uint8_t)n_breaks;
    d[7] = set.pattern;
    d[8] = (uint8_t)((uint32_t)st.step & 0xFFu);
    d[9] = (uint8_t)st.bar16;
    d[10] = (uint8_t)st.slice;
    d[11] = (uint8_t)st.key;
    for (i = 0; i < 4u; i++)
        d[12u + i] = (uint8_t)(st.pads >> (8u * i));
    d[16] = (uint8_t)(st.tape < 0.0f ? 0.0f : st.tape > 1.0f ? 255.0f : st.tape * 255.0f);
    d[17] = (uint8_t)(st.gate < 0.0f ? 0.0f : st.gate > 1.0f ? 255.0f : st.gate * 255.0f);
    d[18] = st.roll_div;
    d[19] = (uint8_t)(st.phase < 0.0f ? 0.0f : st.phase > 1.0f ? 255.0f : st.phase * 255.0f);
    for (i = 0; i < 12u; i++)
        d[20u + i] = (uint8_t)nm[i];
    for (i = 0; i < 3u; i++) {
        d[32u + 2u * i] = (uint8_t)(lane_now[i] & 0xFFu);
        d[33u + 2u * i] = (uint8_t)(lane_now[i] >> 8);
    }
    f[0] = 0xF0; f[1] = 0x7D; f[2] = 0x43; f[3] = 0x48; f[4] = 0x47u; f[5] = 0u;
    k = 6u + pack7(d, 38u, f + 6);
    f[k++] = 0xF7;
    if (!to) {
        (void)plat_sysex_send(f, k);
        return;
    }
    if (plat_midi_out_room(to) < (k + 2u) / 3u)   /* (Bluetooth: USB-MIDI SysEx packets, 3 bytes each, CIN 4 but the
                                                   * last, 5..7; a reply that does not fit now is skipped: the next ask) */
        return;
    for (i = 0; i < k; i += 3u) {
        uint32_t m = k - i < 3u ? k - i : 3u, cin = i + 3u < k ? 4u : 4u + m, pkt = cin, j;
        for (j = 0; j < m; j++)
            pkt |= (uint32_t)f[i + j] << (8u + 8u * j);
        plat_midi_send(pkt, to);
    }
}

/* PULL (cmd 8, BREAK KAP the plugin's FROM FM-1): what the FM-1 has made, piece by piece as it is asked, any time. The ask:
 * {what, offset (2 bytes), bytes (2, at most 256)}; the reply 0x48: {what, offset (2), the whole's size (2), the bytes}. what 0:
 * INFO (below), 1 the 16 patterns (pats), 2 the pads as REC played them (pevs), 3 KICK 1-20 (kmems), 4 the settings (set: the
 * kick playing as edited, the drums, the FX and their extras, the pads', keys' and slices' own, the generator). INFO: 0-3 "FMX1", 4 its
 * version (1), 5 the break, 6 the breaks, 7 the pattern, 8-9 the tempo x10, 10 the kick playing (KICK n - 1), 11 the patterns
 * (16), 12 their steps (32), 13 BRK_PEV_N, 14 KICK_MEMS, 15 0, 16-17 a kick memory's size, 18-33 each pattern's kick (KICK n,
 * 0: the one playing goes on), 34-45 the break's name, 46-47 the break's bars, 48-51 the 16ths' swing x1000 */
static void pull_send(const uint8_t *u)
{
    uint8_t info[52], g[7], *f = (uint8_t *)&demo_sky;
    const uint8_t *src;
    uint32_t what = u[0], off = (uint32_t)u[1] | (uint32_t)u[2] << 8, len = (uint32_t)u[3] | (uint32_t)u[4] << 8, size, i, j, k;
    const brk_break_t *b = brk_get_break();
    if (what == 0u) {
        const char *nm = break_name(set.brk);
        uint32_t sw = (uint32_t)set.swing * 10u;   /* (50..75 %: 500..750) */
        for (i = 0; i < sizeof info; i++)
            info[i] = 0u;
        info[0] = 'F'; info[1] = 'M'; info[2] = 'X'; info[3] = '1'; info[4] = 1u;
        info[5] = set.brk; info[6] = (uint8_t)n_breaks; info[7] = set.pattern;
        info[8] = (uint8_t)(set.tempo_x10 & 0xFFu); info[9] = (uint8_t)(set.tempo_x10 >> 8);
        info[10] = set.kslot; info[11] = (uint8_t)NPAT; info[12] = (uint8_t)PAT_STEPS; info[13] = (uint8_t)BRK_PEV_N;
        info[14] = (uint8_t)KICK_MEMS; info[16] = (uint8_t)(sizeof(kmem_t) & 0xFFu); info[17] = (uint8_t)(sizeof(kmem_t) >> 8);
        for (i = 0; i < 16u; i++)
            info[18u + i] = set.pat_kick[i];
        for (i = 0; i < 12u && nm && nm[i]; i++)
            info[34u + i] = (uint8_t)nm[i];
        info[46] = (uint8_t)(b ? b->bars : 2u);
        for (i = 0; i < 4u; i++)
            info[48u + i] = (uint8_t)(sw >> (8u * i));
        src = info;
        size = sizeof info;
    } else if (what == 1u) {
        src = (const uint8_t *)&pats;
        size = sizeof pats;
    } else if (what == 2u) {
        src = (const uint8_t *)&pevs;
        size = sizeof pevs;
    } else if (what == 3u) {
        src = (const uint8_t *)&kmems;
        size = sizeof kmems;
    } else if (what == 4u) {
        src = (const uint8_t *)&set;
        size = sizeof set;
    } else
        return;
    if (len > 256u)
        len = 256u;
    if (off > size)
        off = size;
    if (len > size - off)
        len = size - off;
    f[0] = 0xF0; f[1] = 0x7D; f[2] = 0x43; f[3] = 0x48; f[4] = 0x48u; f[5] = 0u;
    k = 6u;
    {
        uint8_t h[5];
        h[0] = (uint8_t)what; h[1] = (uint8_t)(off & 0xFFu); h[2] = (uint8_t)(off >> 8); h[3] = (uint8_t)(size & 0xFFu); h[4] = (uint8_t)(size >> 8);
        for (i = 0; i < 5u + len; i += 7u) {   /* (the groups of 7 cross from the head into the bytes) */
            for (j = 0; j < 7u; j++)
                g[j] = i + j < 5u ? h[i + j] : i + j < 5u + len ? src[off + i + j - 5u] : 0u;
            k += pack7(g, 5u + len - i < 7u ? 5u + len - i : 7u, f + k);
        }
    }
    f[k++] = 0xF7;
    (void)plat_sysex_send(f, k);
}

int app_sysex(const uint8_t *p, uint32_t n)
{
    uint8_t *u = (uint8_t *)&demo_sky, a[16];
    uint32_t cmd, len, off, i, code = 0u;
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x43u || p[2] != 0x48u)
        return 0;
    cmd = p[3];
    if (cmd == 7u) {                     /* STATUS: any time, nothing else touched */
        status_send(0u);
        return 1;
    }
    ui.idle_t = plat_ms();
    len = unpack7(p + 4, n - 4u > 600u ? 600u : n - 4u, u);
    if (cmd == 8u) {                     /* PULL: any time */
        if (len >= 5u)
            pull_send(u);
        return 1;
    }
    if (cmd == 1u || cmd == 5u) {        /* INFO, READ: any time */
        if (cmd == 1u) {
            const bank_header_t *h = (const bank_header_t *)plat_data(CU_BASE);
            uint32_t v[4] = {1u | (uint32_t)playing_now() << 8 | n_user << 16 | CU_SECTORS << 24, CU_CAP,
                             n_user ? 16u + h->data_size : 0u, 0u};
            cu_reply(cmd, 0u, (const uint8_t *)v, 12u);
            return 1;
        }
        off = sx_rd32(u);
        len = sx_rd32(u + 4);
        if (len > 256u || off > CU_CAP || len > CU_CAP - off) {
            cu_reply(cmd, 2u, 0, 0u);
            return 1;
        }
        for (i = 0; i < 4u; i++)
            a[i] = u[i];
        {                                /* {offset, bytes}: packed straight from the flash (a, then the bytes) */
            const uint8_t *src = plat_data(CU_BASE + off);
            uint8_t *f = u;
            uint32_t k;
            f[0] = 0xF0; f[1] = 0x7D; f[2] = 0x43; f[3] = 0x48; f[4] = 0x45u; f[5] = 0u;
            k = 6u;
            for (i = 0; i < 4u + len; i += 7u) {   /* (the groups of 7 cross from the offset into the bytes) */
                uint8_t g[7];
                uint32_t j;
                for (j = 0; j < 7u; j++)
                    g[j] = i + j < 4u ? a[i + j] : i + j < 4u + len ? src[i + j - 4u] : 0u;
                k += pack7(g, 4u + len - i < 7u ? 4u + len - i : 7u, f + k);
            }
            f[k++] = 0xF7;
            (void)plat_sysex_send(f, k);
        }
        return 1;
    }
    if (playing_now()) {                 /* the writes stall the sound: stopped only */
        app_warn("STOP FIRST", "TO LOAD A BREAK");
        cu_reply(cmd, 1u, 0, 0u);
        return 1;
    }
    if (cmd == 2u || cmd == 6u) {        /* BEGIN, DELETE: room made, the custom break gone */
        cu_size = cmd == 2u ? sx_rd32(u) : 1u;
        if (cu_size < 16u + 168u && cmd == 2u)
            code = 2u;
        for (i = 0; !code && i < (cu_size + 4095u) / 4096u; i++)
            if (i >= CU_SECTORS || plat_data_erase(CU_BASE + i * 4096u))
                code = i >= CU_SECTORS ? 2u : 3u;
        breaks_count();
        break_ask(0u);
        if (cmd == 2u)
            app_say("RECEIVING", "A BREAK");
    } else if (cmd == 3u) {              /* DATA: after the header, into what BEGIN erased */
        off = sx_rd32(u);
        len -= 4u;
        if (len > 600u || off < 16u || off > cu_size || len > cu_size - off)
            code = 2u;
        else if (plat_data_write(CU_BASE + off, u + 4, len))
            code = 3u;
    } else if (cmd == 4u) {              /* COMMIT: the header last, then the whole checked */
        if (len < 16u || plat_data_write(CU_BASE, u, 16u))
            code = 3u;
        breaks_count();
        if (!code && !n_user)
            code = 4u;
        break_ask(0u);                   /* (the custom break, or the first of the bank) */
    } else
        return 0;
    if (code > 1u)
        app_warn("BREAK NOT LOADED", code == 4u ? "IT DOESN'T CHECK" : "FLASH OR SIZE");
    cu_reply(cmd, code, 0, 0u);
    return 1;
}

#ifdef PLAT_HOST
/* the host simulator's commands: "splash" draws the power-on screen (the device draws it before app_init; the
 * simulator never does) */
static int host_fails;
int app_host_fails(void) { return host_fails; }
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)a; (void)b; (void)c; (void)d;
    if (!strcmp(cmd, "splash")) {
        app_splash();
        return 1;
    }
    if (!strcmp(cmd, "bta_sim")) {       /* bta_sim: a pretend Bluetooth audio (the host has no radio) for the page */
        bta_sim_on = 1u;
        return 1;
    }
    if (!strcmp(cmd, "expect_pev")) {    /* expect_pev N LO HI: the pattern's pads as REC played them, N pieces, LO..HI 16ths of
                                          * a step in all (BREAK KAP FM-1, PRD A-86) */
        uint32_t p = set.pattern % NPAT, k, tot = 0u;
        int bad;
        for (k = 0; k < pevs.n[p]; k++)
            tot += pevs.iv[p][k] >> 9 & 1023u;
        bad = (int)pevs.n[p] != atoi(a) || (int)tot < atoi(b) || (int)tot > atoi(c);
        host_fails += bad ? 1 : 0;
        printf("%s pads as played: %u pieces, %u 16ths of a step (%s, %s..%s)\n", bad ? "FAIL" : "  ok", (unsigned)pevs.n[p], (unsigned)tot, a, b, c);
        for (k = 0; k < pevs.n[p]; k++)
            printf("      pad %u from %u for %u\n", (unsigned)(pevs.iv[p][k] >> 19 & 31u), (unsigned)(pevs.iv[p][k] & 511u), (unsigned)(pevs.iv[p][k] >> 9 & 1023u));
        return 1;
    }
    if (!strcmp(cmd, "expect_keysteps")) {   /* expect_keysteps K LO HI: the pattern's steps REC wrote as a key (K), and those holding
                                          * it on (LO..HI) (BREAK KAP FM-1, PRD A-88) */
        uint32_t p = set.pattern % NPAT, k, nk = 0u, nh = 0u;
        int bad;
        for (k = 0; k < PAT_STEPS; k++)
            if (STEP_IS_KEY(pats.p[p].st[k][1])) {
                if (pats.p[p].st[k][1] & 0x20u)
                    nh++;
                else
                    nk++;
            }
        bad = (int)nk != atoi(a) || (int)nh < atoi(b) || (int)nh > atoi(c);
        host_fails += bad ? 1 : 0;
        printf("%s key steps: %u, holding on: %u (%s, %s..%s)\n", bad ? "FAIL" : "  ok", (unsigned)nk, (unsigned)nh, a, b, c);
        return 1;
    }
    if (!strcmp(cmd, "expect_bpm")) {    /* expect_bpm LO HI (whole BPM): the tempo the engine plays at */
        int32_t x100 = (int32_t)(brk_get_tempo() * 100.0f + 0.5f), bad = x100 < atoi(a) * 100 || x100 > atoi(b) * 100;
        host_fails += bad ? 1 : 0;
        printf("%s tempo %d.%02d BPM (%s..%s)\n", bad ? "FAIL" : "  ok", (int)(x100 / 100), (int)(x100 % 100), a, b);
        return 1;
    }
    return 0;
}
/* the scenarios' checks of the UI's state (expect WHAT VALUE) */
int app_expect(const char *what, int *got)
{
    static const char *const W[] = {"page", "gpage", "kpage", "seq_lane", "fx_focus", "fx_on", "lane_kick",
                                    "lane_hat", "pattern", "brk", "brk_next", "help", "drums_chain", "lobo",
                                    "pfx_on", "pfx_sel", "pfx_latched", "roll_pitch_x10", "pat_pads", "fx_page",
                                    "mb_solo", "mb_thr_low", "mb_slot2_thr_low", "pfx_type", "pfx_voices",
                                    "pfx_busy", "pads", "midi_ch", "midi_out", "fx1_mix", "fx1_type", "gate",
                                    "step", "pat_next", "key", "key_n", "klen0", "n_user", "n_breaks", "tempo_x10",
                                    "song", "song_has", "chain_n", "chain_pos", "chain_sel", "chain_on", "pat_pev", "sync_ofs"};
    int v[48];
    uint32_t i;
    brk_status_t st;
    v[0] = ui.page;
    v[1] = ui.gpage;
    v[2] = ui.kpage;
    v[3] = ui.seq_lane;
    v[4] = ui.fx_focus;
    v[5] = set.fx.slot[ui.fx_focus & 3u].on;
    v[6] = pat_now()->lane[LANE_KICK];
    v[7] = pat_now()->lane[LANE_HAT];
    v[8] = set.pattern;
    v[9] = set.brk;
    v[10] = brk_next;
    v[11] = ui.help;
    v[12] = set.drums_chain;
    v[13] = ui.lobo_t != 0u;
    v[14] = (int)pfx_on();
    v[15] = pfx_sel;
    v[16] = pfx_latched;
    v[17] = (int)(set.pads.roll_pitch * 10.0f + (set.pads.roll_pitch < 0.0f ? -0.5f : 0.5f));
    v[18] = 0;                           /* the steps of the pattern playing with a pad REC wrote */
    for (i = 0; i < PAT_STEPS; i++)
        v[18] += step_pads(pat_now()->st[i]) != 0u;
    v[19] = FXPG;
    v[20] = set.mbc[ui.fx_focus & 3u].solo;
    v[21] = (int)(brk_mb_thr_db(set.mbc[ui.fx_focus & 3u].thr[MB_LOW]) - 0.5f);   /* whole dB */
    v[22] = (int)(brk_mb_thr_db(set.mbc[1].thr[MB_LOW]) - 0.5f);
    v[23] = set.pfx[pfx_sel % NPFX].type;
    v[24] = 0;
    for (i = 0; i < BRK_PAD_V; i++)      /* the voices given to keys */
        v[24] += pfx_owner[i] != 0u;
    v[25] = (int)brk_fx_pad_busy();
    brk_status(&st);
    v[26] = (int)st.pads;                /* the HOME pads on (engine) */
    v[27] = set.midi_ch;
    v[28] = set.midi_out;
    v[29] = (int)(set.fx.slot[0].mix * 127.0f + 0.5f);
    v[30] = set.fx.slot[0].type;
    v[31] = set.gate;
    v[32] = st.step;
    v[33] = pat_next;
    v[34] = st.key;                      /* the white key (slice) held, -1 none */
    v[35] = (int)st.key_n;               /* its repeats */
    v[36] = set.keys[0].len;             /* the first key's LENGTH (BRK_KEY_SLICES' index) */
    v[37] = (int)n_user;                 /* a custom break (break 1) */
    v[38] = (int)n_breaks;
    v[39] = set.tempo_x10;
    v[40] = set.song;                    /* (BREAK KAP FM-1: SONGS) */
    v[41] = song_has;
    v[42] = set.chain_n;
    v[43] = chain_pos;
    v[44] = chain_sel;
    v[45] = set.chain_on;
    v[47] = set.sync_ofs;
    v[46] = pevs.n[set.pattern % NPAT];  /* what REC held in it: pads, ARP keys */
    for (i = 0; i < 48u; i++)
        if (!strcmp(what, W[i])) {
            *got = v[i];
            return 1;
        }
    return 0;
}
#endif
