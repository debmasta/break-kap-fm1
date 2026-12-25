/* SPDX-License-Identifier: MPL-2.0 */
/* CHOPPAH on fm1-base: the app's unity build (compiled into fm1-base's device/unity.c after the platform, so gfx.c's
 * cv_* drawing and the plat_* calls are in scope) and the glue between the contract (app.h) and the engine
 * (dsp/brk.c, dsp/brk_fx.c: their own -O2 units).
 *
 * M1 scope (PRD 13): the built-in break, 16 slices on the white keys, the 11 pads on the black keys, play / reset,
 * tempo and tap tempo, pitch on OCT-/OCT+, the generator, the four FX and the DJ filter, settings kept by SAVE.
 * Breaks: the bank built into the image (app/bank_data.h, which ./build.sh generates from breaks/breaks.txt), chosen
 * on ALGORITHM; a build with no bank falls back to one synthesised break. */
#include <stddef.h>
#include "adpcm.h"
#include "brk_bank.h"
#include "brk_math.h"
#include "brk_synth.h"
#include "kick.h"
#include "perc.h"
#if defined(__has_include)
#if __has_include("bank_data.h")
#include "bank_data.h"
#include "snare_data.h"
#define CH_HAVE_BANK 1
#endif
#endif
#ifndef CH_HAVE_BANK
#define CH_HAVE_BANK 0
#endif

/* ------------------------------------------------------------------ settings --- */
#define NPFX 11u                         /* the ARP page's black keys: an effect slot each (PRD B-55) */
#define SET_MAGIC 0x37504843u            /* "CHP7" (the soundboard gone, the drums and patterns in): another magic
                                          * loads defaults */
/* From CHP7 on the settings only grow at the end: a shorter save (an older firmware's) loads into the front and the
 * fields after it keep their defaults (SET_SIZE_MIN: CHP7's size; an append keeps it). A change that isn't an append
 * needs a new magic (and loses the saves). */
typedef struct {
    perc_voice_t v[2];
    float volume;
} perc2_t;                               /* the snare's and the hat's, as CHOPPAH's perc_t (52 bytes: the saves) */
typedef struct {
    uint32_t magic;
    uint16_t tempo_x10;                  /* 400..3000 */
    int8_t pitch;                        /* semitones */
    uint8_t swing;                       /* 50..75 % */
    brk_gen_t gen;
    brk_fx_t fx;
    uint8_t brk;                         /* the break: 0 the synthesised one, 1.. the bank's slots */
    uint8_t clk_in;                      /* MIDI clock in: 0 off, 1 follow (the tempo, start / stop) */
    uint8_t clk_out;                     /* MIDI clock out: 0 off, 1 on (24 a beat while playing, start / stop) */
    uint8_t ble_off;                     /* Bluetooth MIDI: 0 on (the default), 1 off */
    uint8_t midi_to;                     /* where MIDI goes: 0 USB and Bluetooth, 1 USB, 2 Bluetooth */
    uint8_t pitch_keep;                  /* pitch: 1 KEEP LENGTH (granular; the default), 2 SPEED (repitch), 3 RESAMPLE */
    uint8_t grain_ms;                    /* its grains, 10..80 ms */
    uint8_t gate;                        /* how much of each slice sounds, 5..100 % (100: off) */
    uint8_t snap;                        /* where a key lands while playing: SNAP_SL index + 1 */
    uint8_t brk_level;                   /* the MIXER's BREAK fader, 0..100 % */
    uint8_t drums_chain;                 /* the drums (kick, snare, hat): 1 through the FX chain, 0 around it */
    uint8_t pattern;                     /* the pattern playing, 0..NPAT-1 (patterns: their own store object) */
    uint8_t bta_on;                      /* Bluetooth audio out (GLOBAL, third part): on at power-on, the last device
                                          * connected again */
    uint8_t bta_rsv;                     /* (the SBC coding's byte: it was a knob once, but the knob is gone; the byte
                                          * stays, so older saves keep their size) */
    uint8_t click;                       /* the metronome's click (TAP K4): its level, 0 (off) .. 100 %, on each beat
                                          * while playing (was a spare byte: older saves have it off) */
    uint8_t rsv;
    brk_padset_t pads;                   /* the pads' own settings (K1-K4 while a pad is held) */
    brk_keyset_t keys[BRK_KEYS];         /* each white key's loop: length, pitch, start, mode (K1-K4 while held) */
    brk_slicefx_t slx[BRK_KEYS];         /* each slice's own effect and level (a key held, FX: its other layer) */
    kick_t kick;                         /* the kick (PRD K-*): its sound and level */
    perc2_t perc;                        /* the snare and the hat (PRD K-10): their sounds and level (LOAF BREAKER's
                                          * engine has four voices: the clap saved at the end, the open hat the hat's) */
    uint8_t rsv2[8];                     /* (v0.52's fills, gone; their bytes kept: older saves still load) */
    uint8_t rsv3[20];                    /* (3 Nov 2026's overlay effects, PRD B-52, gone 8 Nov 2026: their bytes kept) */
    /* (appended 4 Nov 2026: MB COMP's detail per FX slot, PRD A-49a; it moves with its slot) */
    brk_mbc_t mbc[BRK_FX_SLOTS];
    /* (appended 4 Nov 2026: every slot's extras, its MORE and MOD pages, PRD A-49b; they move with their slot) */
    brk_fxx_t fxx[BRK_FX_SLOTS];
    /* (appended 8 Nov 2026: the ARP page's black keys, each an effect slot, PRD B-55) */
    brk_fxslot_t pfx[NPFX];
    brk_fxx_t pfxx[NPFX];
    /* (appended 13 Nov 2026: GLOBAL's CHANNEL part, PRD A-72..A-74, A-77; 0 = OMNI, nothing out: older saves too) */
    uint8_t midi_ch;                     /* the channel notes, CC and program changes come in on (and go out on):
                                          * 0 any (out: 1), 1..16 that one */
    uint8_t midi_out;                    /* MO_*: what goes out besides the clock */
    uint8_t rsv4[2];
    /* (appended 29 Nov 2026, BREAK KAP FM-1: LOAF BREAKER's kick, its SYNTH and its KICK LAB; 0: as it always sounded) */
    int8_t ksyn[KS_N];                   /* KS_*: -50 .. +50 */
    kick_lab_t klab;
    perc_voice_t clap;                   /* LOAF BREAKER's CLAP (its 909 to start) */
    uint8_t kslot;                       /* the kick playing: KICK 1-20 (0..19; OBJ_KMEM keeps their sounds) */
    uint8_t pat_kick[16];                /* each pattern's kick: KICK n + 1 (0: the one playing goes on) */
    /* (appended 29 Nov 2026, BREAK KAP FM-1, PRD A-85: the CLOUD keys' sound, a key in CLOUD held, FX) */
    grain_set_t cloud;
    /* (appended 21 Dec 2026, BREAK KAP FM-1: the ARP page's first five keys are PlayLoop FM's; 0 in a save from before) */
    uint8_t arp_pl;
    /* (appended 21 Dec 2026, BREAK KAP FM-1: the SNARE a sample cut from a break, snare_data.h: 1 .. SN_COUNT; 0 the
     * synthesised snare) */
    uint8_t snsamp;
    /* (appended 21 Dec 2026, BREAK KAP FM-1: the SONG last loaded or saved, 1 .. SONGS; 0 none: ui/song.c) */
    uint8_t song;
    /* (appended 21 Dec 2026, BREAK KAP FM-1: the song's CHAIN of patterns, ui/song.c: each entry the pattern (low
     * nibble) and its rounds - 1 (high); chain_n of them; chain_on: PLAY runs it) */
    uint8_t chain[32];
    uint8_t chain_n, chain_on;
    /* (appended 22 Dec 2026, BREAK KAP FM-1: the SYNC OFFSET, SELECT while an outside clock leads: the loop this many
     * ms after the clock, or (< 0) ahead of it: what the sound takes to come in over USB) */
    int16_t sync_ofs;
    /* (appended 25 Dec 2026, BREAK KAP FM-1: the HALF pad's STRETCH and the FREEZE pad's GLITCH, CHOPPAH 2.0's) */
    brk_padmode_t pmode;
} settings_t;
#define SET_SIZE_MIN offsetof(settings_t, rsv2)   /* the shortest save that loads: CHP7's first size */
_Static_assert(sizeof(settings_t) <= 3840u, "a store object holds 3840 bytes");
static settings_t set;
static uint8_t set_dirty;
static uint8_t foot_dirty;               /* a setting changed: the slicer's foot shows the new value */

/* the ARP page's keys: (BREAK KAP FM-1, 21 Dec 2026) PlayLoop FM's ORBE, COMB, an FM, its CRUSH and FUZZ; then ring mod,
 * flanger, a gate, tape wow, a delay and a reverb throw. n: the first n keys (a save from before gets the first five) */
static void arp_defaults(uint32_t n)
{
    static const uint8_t T[NPFX] = {FXT_ORBE, FXT_COMB, FXT_FM, FXT_CRUSH, FXT_FUZZ, FXT_RING,
                                    FXT_FLANGER, FXT_TREMOLO, FXT_TAPE, FXT_DELAY, FXT_REVERB};
    static const float P[NPFX][4] = {{0.3f, 0.684f, 0.4375f, 1.0f}, {70.0f / 95.0f, 2.0f / 3.0f, 0.0f, 1.0f},
                                     {0.5f, 0.4f, 0.25f, 1.0f}, {0.6f, 0.0f, 0.0f, 1.0f},
                                     {0.5f, 0.0f, 0.0f, 1.0f}, {0.45f, 0.30f, 0.0f, 1.0f},
                                     {0.45f, 0.80f, 0.85f, 1.0f}, {0.60f, 1.00f, 0.0f, 1.0f},
                                     {0.50f, 0.50f, 0.70f, 1.0f}, {2.0f / 7.0f, 0.60f, 0.5f, 0.8f},
                                     {0.75f, 0.40f, 0.25f, 0.6f}};
    uint32_t k;
    for (k = 0; k < n && k < NPFX; k++) {
        brk_fx_slot_defaults(&set.pfx[k], T[k]);
        set.pfx[k].on = 1u;
        set.pfx[k].p[0] = P[k][0];
        set.pfx[k].p[1] = P[k][1];
        set.pfx[k].p[2] = P[k][2];
        set.pfx[k].mix = P[k][3];
        brk_fxx_defaults(&set.pfxx[k], T[k]);
    }
}
/* BREAK KAP FM-1: the SNARE a break's own (snare_data.h, 1 .. SN_COUNT) or 0 the synthesised one; a sample comes in as
 * recorded: TUNE in the middle (its pitch, +-12 semitones), DECAY all the way up (no fade), TONE open */
static void snare_sample(uint32_t i)
{
    set.snsamp = (uint8_t)(i <= SN_COUNT ? i : 0u);
    if (!set.snsamp)
        return;
    set.perc.v[0].tune = 0.5f;
    set.perc.v[0].decay = 1.0f;
    set.perc.v[0].tone = 0.5f;
}

static void settings_defaults(void)
{
    uint32_t k;
    uint8_t *z = (uint8_t *)&set;
    for (k = 0; k < sizeof set; k++)     /* (every field: no leftovers from a save that didn't load) */
        z[k] = 0u;
    set.magic = SET_MAGIC;
    set.tempo_x10 = 1700u;               /* jungle tempo */
    set.swing = 50u;
    set.gen.anchor = 0.7f;
    set.gen.roll = 0.3f;
    set.gen.fill = 0.5f;
    set.gen.phrase_bars = 4u;
    brk_fx_defaults(&set.fx);
    set.pitch_keep = 1u;
    set.pmode.str_rate = 2u;             /* 4x, at once, back at once; GLITCH: 1/8, 70 % */
    set.pmode.glt_grid = 1u;
    set.pmode.glt_amt = 70u;
    set.grain_ms = 30u;
    set.gate = 100u;
    set.snap = 5u;                       /* 1 slice */
    set.brk_level = 100u;
    set.drums_chain = 1u;
    brk_padset_defaults(&set.pads);
    for (k = 0; k < BRK_KEYS; k++) {
        brk_keyset_defaults(&set.keys[k]);
        brk_slicefx_defaults(&set.slx[k]);
    }
    brk_cloud_defaults(&set.cloud);
    kick_defaults(&set.kick);
    {                                    /* (LOAF BREAKER's 909 kit: the snare, the hat, the clap) */
        perc_t pd;
        perc_defaults(&pd);
        set.perc.v[0] = pd.v[PV_SNARE];
        set.perc.v[1] = pd.v[PV_HAT];
        set.perc.volume = pd.volume;
        set.clap = pd.v[PV_CLAP];
    }
    for (k = 0; k < BRK_FX_SLOTS; k++) {
        brk_mbc_defaults(&set.mbc[k]);
        brk_fxx_defaults(&set.fxx[k], set.fx.slot[k].type);
    }
    arp_defaults(NPFX);
    set.arp_pl = 1u;
    snare_sample(1u);                    /* (BREAK KAP: the Amen's snare) */
}

/* LOAF BREAKER's built-in kicks' part outside kick_t (its app.c KT_X, 0.9.95, FLEXOR): their SYNTH (KS_*) and KICK
 * LAB (TAIL MODE, NOTE, CURVE, TAIL FILTER, its time, TAIL DRIVE); on: set over the cleared ones as the preset is
 * chosen (its KICK EQ is not here) */
typedef struct {
    uint8_t on;
    int8_t syn[KS_N];
    uint8_t mode, note, curve, filt, ftime, drive;
} kt_x_t;
static const kt_x_t KT_X[KICK_PRESETS] = {
    {1, {10, 0, -50, 0, 0, 0, 0, 0}, 1, 0, 0, 0, 0, 0},       /* 909 */
    {1, {0, 0, -30, 0, 25, 10, 0, 0}, 1, 0, 0, 0, 0, 0},      /* TECHNO */
    {1, {15, 0, 0, 0, 0, 0, 30, 0}, 1, 0, 0, 20, 60, 0},      /* EARLY HC */
    {0, {0}, 0, 0, 0, 0, 0, 0},                              /* ROTTERDAM */
    {1, {0}, 1, 0, 0, 35, 60, 0},                            /* INDUSTRIAL */
    {0, {0}, 0, 0, 0, 0, 0, 0},                              /* DISTORTO */
    {1, {20, 12, -50, 0, 0, 0, 0, 0}, 1, 0, 0, 0, 0, 100},    /* TERROR */
    {1, {20, 12, -50, 0, 0, 0, 0, 0}, 0, 0, 0, 0, 0, 100},    /* SPINE */
    {1, {10, 0, -40, 0, 0, 0, 0, 0}, 1, 0, 0, 20, 60, 40},    /* 909 DRIVE */
    {1, {0}, 1, 0, 0, 15, 60, 70},                           /* GABBER */
    {1, {15, 10, -40, 0, 0, 0, 0, 0}, 1, 8, 0, 15, 60, 85},   /* MILLENNIUM */
    {1, {0, 0, 0, 0, 20, 0, 0, 0}, 1, 0, 0, 45, 55, 0},       /* DOOMCORE */
};
static void kick_extra_to(uint32_t p, int8_t *syn, kick_lab_t *lab)   /* a built-in kick's SYNTH and LAB (cleared,
                                          * then its own) */
{
    const kt_x_t *x = &KT_X[p % KICK_PRESETS];
    uint32_t j;
    for (j = 0; j < KS_N; j++)
        syn[j] = x->on ? x->syn[j] : 0;
    memset(lab, 0, sizeof *lab);
    lab->pre = (uint8_t)(p + 1u);
    if (!x->on)
        return;
    lab->mode = x->mode;
    lab->note = x->note;
    lab->curve = x->curve;
    lab->filt = x->filt;
    lab->ftime = x->ftime;
    lab->drive = x->drive;
}
static void kick_extra(uint32_t p) { kick_extra_to(p, set.ksyn, &set.klab); }

/* LOAF BREAKER's kick memories, KICK 1-20 (BREAK KAP FM-1): each its own sound (kick_t, SYNTH, LAB), the one playing
 * set.kslot (set.kick and the rest are its working copy: switching away keeps its changes); they begin as the eleven
 * built-in kicks in order, then again. In the pool; SAVE keeps them (OBJ_KMEM, 3124 B) */
#define KICK_MEMS 20u
#define KMEM_MAGIC 0x324D4B42u           /* "BKM2" (BKM1: KICK 12-20 the eleven again; loaded, they become these) */
#define KMEM_MAGIC1 0x314D4B42u
typedef struct {
    kick_t k;
    int8_t syn[KS_N];
    kick_lab_t lab;
} kmem_t;
static struct {
    uint32_t magic;
    kmem_t m[KICK_MEMS];
} kmems PLAT_POOL;
/* KICK 12-20: nine of the eleven made over (another drive, a rumble, a scream, another tail), each its name (its LAB's
 * pre: KICK_PRESETS + 1 + its place) */
typedef struct {
    const char *name;
    uint8_t pos;                         /* its built-in: KICK_PRESET_ORD's place */
    uint8_t tamt, ttype, t2, t2scream, mode, amt;   /* DISTO, its TYPE, SCREAM, its SCREAM, LAB's TAIL and AMOUNT (0xFF:
                                          * the built-in's) */
    int8_t rum, rtime;                   /* SYNTH's RUMBLE, LENGTH */
} kvar_t;
#define KX 0xFFu
static const kvar_t KVAR[KICK_MEMS - KICK_PRESETS_ON] = {
    {"TERROR WRAP", 6, KX, 7, KX, KX, KX, KX, 0, 0},
    {"GABBER FUZZ", 8, 45, 8, KX, KX, KX, KX, 0, 0},
    {"909 TUBE", 0, 35, 4, KX, KX, KX, KX, 0, 0},
    {"DEEP TECHNO", 2, KX, KX, KX, KX, KX, KX, 40, 20},
    {"SCREAM HC", 3, KX, KX, 45, 20, KX, KX, 0, 0},
    {"ROTTER SPLIT", 4, KX, KX, KX, KX, 2, 60, 0, 0},
    {"DOOM CRUSH", 10, 40, 2, KX, KX, KX, KX, 0, 0},
    {"MILLEN SINE", 9, KX, 6, KX, KX, KX, KX, 0, 0},
    {"INDUS CHOP", 5, KX, KX, KX, KX, 4, 50, 0, 0},
};
static void kmem_default(uint32_t n)     /* KICK n + 1 as it begins */
{
    kmem_t *m = &kmems.m[n % KICK_MEMS];
    const kvar_t *v = n >= KICK_PRESETS_ON ? &KVAR[(n - KICK_PRESETS_ON) % (KICK_MEMS - KICK_PRESETS_ON)] : 0;
    uint32_t p = KICK_PRESET_ORD[v ? v->pos : n];
    kick_defaults(&m->k);
    kick_preset(&m->k, p);
    kick_extra_to(p, m->syn, &m->lab);
    if (!v)
        return;
    if (v->tamt != KX)
        KICK_TERROR(&m->k) = v->tamt;
    if (v->ttype != KX)
        KICK_T_TYPE(&m->k) = v->ttype;
    if (v->t2 != KX)
        KICK_TERROR2(&m->k) = v->t2;
    if (v->t2scream != KX)
        KICK_T2_SCREAM(&m->k) = v->t2scream;
    if (v->mode != KX)
        m->lab.mode = v->mode;
    if (v->amt != KX)
        m->lab.amt = v->amt;
    if (v->rum)
        m->syn[KS_RUMBLE] = v->rum;
    if (v->rtime)
        m->syn[KS_RTIME] = v->rtime;
    m->lab.pre = (uint8_t)(KICK_PRESETS + 1u + (n - KICK_PRESETS_ON));
}
static void kmem_defaults(void)
{
    uint32_t n;
    kmems.magic = KMEM_MAGIC;
    for (n = 0; n < KICK_MEMS; n++)
        kmem_default(n);
}
static void kmem_keep(void)              /* the kick playing's changes into its memory */
{
    kmem_t *m = &kmems.m[set.kslot % KICK_MEMS];
    m->k = set.kick;
    memcpy(m->syn, set.ksyn, sizeof m->syn);
    m->lab = set.klab;
}
static void kmem_go(uint32_t n)          /* KICK n + 1 playing (its volume: the MIXER's, kept) */
{
    const kmem_t *m;
    float vol = set.kick.volume;
    kmem_keep();
    set.kslot = (uint8_t)(n % KICK_MEMS);
    m = &kmems.m[set.kslot];
    set.kick = m->k;
    set.kick.volume = vol;
    memcpy(set.ksyn, m->syn, sizeof set.ksyn);
    set.klab = m->lab;
}

static int pitch_keeps(void) { return set.pitch_keep != 2u; }   /* KEEP LENGTH unless SPEED was chosen */
static const char *pitch_name(void) { return set.pitch_keep == 3u ? "RESAMPLE" : pitch_keeps() ? "KEEP LENGTH" : "SPEED"; }

/* the snap: where a white key pressed while playing lands, in slices (GLOBAL, second half, K3) */
#define SNAPS 7u
static const float SNAP_SL[SNAPS] = {0.0f, 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f};
static const char *const SNAP_NAME[SNAPS] = {"OFF", "1/8 SLICE", "1/4 SLICE", "1/2 SLICE", "1 SLICE", "2 SLICES",
                                             "4 SLICES"};
static const char *const SNAP_SHORT[SNAPS] = {"OFF", "1/8 SL", "1/4 SL", "1/2 SL", "1 SL", "2 SL", "4 SL"};
static uint32_t snap_index(void) { return set.snap && set.snap <= SNAPS ? set.snap - 1u : 4u; }

static void settings_apply(void)
{
    brk_tempo((float)set.tempo_x10 * 0.1f);
    brk_pitch((float)set.pitch);
    brk_swing((float)set.swing * 0.01f);
    brk_gen(&set.gen);
    brk_fx_set(&set.fx);
    {
        uint32_t k;
        for (k = 0; k < BRK_FX_SLOTS; k++) {
            brk_fx_set_mbc(k, &set.mbc[k]);
            brk_fx_set_fxx(k, &set.fxx[k]);
        }
    }
    brk_fx_tempo((float)set.tempo_x10 * 0.1f);
    brk_padset(&set.pads);
    brk_padmode(&set.pmode);
    brk_pitch_mode(set.pitch_keep == 3u ? 2 : pitch_keeps(), (float)(set.grain_ms ? set.grain_ms : 30u));
    brk_gate((float)(set.gate ? set.gate : 100u) * 0.01f);
    brk_snap(SNAP_SL[snap_index()]);
    kick_set(&set.kick);
    kick_set_synth(set.ksyn);            /* (LOAF BREAKER's SYNTH and KICK LAB) */
    kick_set_lab(&set.klab);
    {                                    /* the engine's four: snare, hat, clap, the hat open (its sound, longer) */
        perc_t pa;
        pa.v[PV_SNARE] = set.perc.v[0];
        pa.v[PV_HAT] = set.perc.v[1];
        pa.v[PV_CLAP] = set.clap;
        pa.v[PV_STAB] = set.perc.v[1];
        pa.v[PV_STAB].decay = brk_clampf(set.perc.v[1].decay + 0.4f, 0.0f, 1.0f);
        pa.volume = set.perc.volume;
        perc_set(&pa);
    }
    {                                    /* (BREAK KAP: the snare's sample, or the synthesis) */
        static uint8_t sn_was = 0xFFu;   /* (the sample handed over only when it changes: the render never sees
                                          * it half set) */
        uint8_t x[PX_N] = {0};
        uint32_t i = set.snsamp && set.snsamp <= SN_COUNT ? set.snsamp - 1u : 0u;
        if (set.snsamp && set.snsamp <= SN_COUNT) {
            if (sn_was != set.snsamp)
                perc_set_sample(PV_SNARE, SN_DATA[i], SN_LEN[i], SN_RATE);
            x[PX_RSV] = PX_SAMPLE;
        }
        sn_was = set.snsamp;
        perc_set_x(PV_SNARE, x);
    }
    {
        uint32_t k;
        for (k = 0; k < BRK_KEYS; k++) {
            brk_keyset(k, &set.keys[k]);
            brk_slicefx(k, &set.slx[k]);
        }
        brk_cloud(&set.cloud);
    }
}

static void changed(void)
{
    set_dirty = 1u;
    foot_dirty = 1u;
    settings_apply();
}

/* ------------------------------------------------------------------ patterns --- */
/* the pattern sequencer (PRD B-20..B-22): 16 patterns, each 32 steps of the break (2 bars: slice or follow, pitch,
 * ratchet, reverse; the engine plays them, brk_step_set) and 16-step lanes for the kick, the snare and the hat (each
 * bar). Saved with SAVE in their own store object. PRESETS picks one: while playing it takes over at the end of the
 * loop */
#define NPAT 16u
#define PAT_STEPS 32u
#define PAT_MAGIC 0x31544150u            /* "PAT1" */
enum { LANE_KICK, LANE_SNARE, LANE_HAT, LANE_CLAP, NLANES };   /* (LANE_CLAP: pat_t's spare word, BREAK KAP FM-1) */
typedef struct {
    uint8_t st[PAT_STEPS][4];            /* per step: slice + 2 (0 off, 1 follow the loop, 2.. slice 1..), pitch
                                          * (int8), flags (bit 0 reverse, bits 1-2 ratchet - 1; BREAK KAP FM-1: bits
                                          * 3-5 the pads' bits 8-10, bit 7 set: the pads are a mask), the pads held
                                          * there (REC: bits 0-7; with bit 7 of flags clear, one pad, PAD_* + 1) */
    uint16_t lane[NLANES];               /* bit n: the drum hits on step n of each bar (the hat open on step n: st[n][2]
                                          * bit 6, n < 16; BREAK KAP FM-1) */
} pat_t;                                 /* 136 bytes */
static struct {
    uint32_t magic;
    pat_t p[NPAT];
} pats PLAT_POOL;                        /* (in the pool: fm1-base fd959f2's Bluetooth audio took the RAM's last bytes) */
_Static_assert(sizeof pats <= 3840u, "a store object holds 3840 bytes");
/* REC's pads as played (BREAK KAP FM-1, PRD A-86): each pattern's black keys held while REC was on, each when it began and for
 * how long in 16ths of a step (brk_padev's intervals), not rounded to its steps. In the pool; SAVE keeps them (OBJ_PEV) */
#define PEV_MAGIC 0x31564550u            /* "PEV1" */
static struct {
    uint32_t magic;
    uint8_t n[NPAT];
    uint32_t iv[NPAT][BRK_PEV_N];
} pevs PLAT_POOL;
_Static_assert(sizeof pevs <= 3840u, "a store object holds 3840 bytes");
static void pev_defaults(void)
{
    uint32_t i;
    pevs.magic = PEV_MAGIC;
    for (i = 0; i < NPAT; i++)
        pevs.n[i] = 0u;
}
/* each pattern's ARP effects (BREAK KAP FM-1, 21 Dec 2026): the eleven keys' effects and settings as they were when the
 * pattern was left (or saved); a pattern picked brings its own back. One never left keeps what plays. SAVE keeps them
 * (OBJ_PSN); the MORE and MOD pages (pfxx) stay the page's own */
#define PSN_MAGIC 0x314E5350u            /* "PSN1" */
static struct {
    uint32_t magic;
    uint8_t has[NPAT];
    brk_fxslot_t s[NPAT][NPFX];
} psn PLAT_POOL;
_Static_assert(sizeof psn <= 3840u, "a store object holds 3840 bytes");
static void psn_take(uint32_t p)         /* the ARP keys as they are now: pattern p's */
{
    uint32_t k;
    p %= NPAT;
    for (k = 0; k < NPFX; k++)
        psn.s[p][k] = set.pfx[k];
    psn.has[p] = 1u;
}
static void psn_apply(uint32_t p)        /* pattern p's ARP keys back (if it has its own); a new effect: its pages anew */
{
    uint32_t k;
    p %= NPAT;
    if (!psn.has[p])
        return;
    for (k = 0; k < NPFX; k++) {
        if (psn.s[p][k].type != set.pfx[k].type)
            brk_fxx_defaults(&set.pfxx[k], psn.s[p][k].type);
        set.pfx[k] = psn.s[p][k];
    }
}
static void psn_defaults(void)
{
    uint32_t p;
    psn.magic = PSN_MAGIC;
    for (p = 0; p < NPAT; p++)
        psn.has[p] = 0u;
}
static volatile uint16_t lane_now[NLANES];   /* the pattern playing's lanes, for the render */
static uint8_t pat_bar;                  /* (pat_next: at the next bar, as its first: a program change on a clock) */
static int8_t pat_next = -1;             /* a pattern picked while playing: it starts at the loop's end */

static void pat_defaults(void)
{
    uint32_t i, k;
    pats.magic = PAT_MAGIC;
    for (i = 0; i < NPAT; i++) {
        pat_t *p = &pats.p[i];
        for (k = 0; k < PAT_STEPS; k++) {
            p->st[k][0] = 1u;            /* follow the loop */
            p->st[k][1] = p->st[k][2] = p->st[k][3] = 0u;
        }
        p->lane[LANE_KICK] = p->lane[LANE_SNARE] = p->lane[LANE_HAT] = p->lane[LANE_CLAP] = 0u;   /* the drums start empty */
    }
}
/* a step's byte 1: its pitch (-12..12), or (BREAK KAP FM-1, PRD A-88) 0x40 | 0x20 when held on: REC wrote a white key, the step
 * plays the key with its settings (values 0x40..0x7F: never a pitch) */
#define STEP_IS_KEY(v) (((v) & 0xC0u) == 0x40u)
static uint32_t step_pads(const uint8_t *b)   /* a step's pads REC wrote (bit PAD_*) */
{
    if (b[2] & 0x80u)
        return b[3] | ((uint32_t)(b[2] >> 3) & 7u) << 8;
    return b[3] >= 1u && b[3] <= BRK_NPADS ? 1u << (b[3] - 1u) : 0u;   /* (one pad: 29 Nov 2026's first REC) */
}
static void step_pads_put(uint8_t *b, uint32_t m)
{
    m &= (1u << BRK_NPADS) - 1u;
    b[3] = (uint8_t)m;
    b[2] = (uint8_t)((b[2] & 0x47u) | ((m >> 8) & 7u) << 3 | (m ? 0x80u : 0u));   /* (the hat's OPEN, bit 6, kept) */
}
static void pat_step_out(uint32_t k)     /* step k of the pattern playing, to the engine */
{
    const uint8_t *b = pats.p[set.pattern % NPAT].st[k];
    brk_step_t s;
    s.slice = (int8_t)(b[0] >= 2u ? (int32_t)b[0] - 2 : BRK_NO_SLICE);
    s.on = (uint8_t)(b[0] != 0u);
    s.pitch = (int8_t)b[1];
    s.flags = (uint8_t)(b[2] & 1u ? STEP_REVERSE : 0u);
    if (STEP_IS_KEY(b[1])) {             /* (REC wrote a white key: played as the key) */
        s.pitch = 0;
        s.flags |= (uint8_t)(STEP_KEY | (b[1] & 0x20u ? STEP_KEYHOLD : 0u));
    }
    s.ratchet = (uint8_t)(((b[2] >> 1) & 3u) + 1u);
    s.prob = 100u;
    s.pads = (uint16_t)step_pads(b);    /* the pads REC wrote here */
    brk_step_set(k, &s);
}
static volatile uint16_t hat_open_now;   /* the hat's steps open (BREAK KAP FM-1, LOAF BREAKER's OH) */
static void pat_lanes_out(void)
{
    uint32_t l, m = 0u;
    for (l = 0; l < NLANES; l++)
        lane_now[l] = pats.p[set.pattern % NPAT].lane[l];
    for (l = 0; l < 16u; l++)
        m |= (pats.p[set.pattern % NPAT].st[l][2] >> 6 & 1u) << l;
    hat_open_now = (uint16_t)m;
}
static void changed(void);
static void pat_apply(void)              /* the pattern playing, all of it to the engine (and its kick: KICK n) */
{
    uint32_t k, pk = set.pat_kick[set.pattern % 16u];
    for (k = 0; k < PAT_STEPS; k++)
        pat_step_out(k);
    pat_lanes_out();
    if (pk && pk - 1u != set.kslot && kmems.magic == KMEM_MAGIC) {
        kmem_go(pk - 1u);
        changed();
    }
}
static void pat_read_back(void)          /* the engine's steps into the pattern playing (after RANDOMIZE) */
{
    uint32_t k;
    for (k = 0; k < PAT_STEPS; k++) {
        brk_step_t s;
        uint8_t *b = pats.p[set.pattern % NPAT].st[k];
        brk_step_get(k, &s);
        b[0] = (uint8_t)(!s.on ? 0u : s.slice >= 0 ? (uint32_t)s.slice + 2u : 1u);
        if (!STEP_IS_KEY(b[1]) || !s.on || s.slice + 2 != (int32_t)b[0])
            b[1] = (uint8_t)s.pitch;     /* (a key step RANDOMIZE left: still the key) */
        b[2] = (uint8_t)((b[2] & 0xF8u) | (s.flags & STEP_REVERSE ? 1u : 0u) |
                         ((uint32_t)(s.ratchet ? s.ratchet - 1u : 0u) & 3u) << 1);   /* (the pads' bits kept) */
    }
}

/* ------------------------------------------------------------------- engine --- */
static int16_t pcm_a[CH_PCM_MAX] PLAT_POOL;
#define CH_RUM_LEN 4096u                 /* LOAF BREAKER's RUMBLE: its delay line (as LOAF BREAKER's) */
static int16_t rum_line[CH_RUM_LEN] PLAT_POOL;
#define CH_DUB_LEN 30720u                /* the dub delay's line: 0.70 s a side, 3/8 down to 97 BPM, 1/2 to 172 */
static int16_t dub_line[CH_DUB_LEN] PLAT_POOL;
static uint32_t pfx_mem[BRK_PAD_V * BRK_PAD_ST_BYTES / 4u] PLAT_POOL;   /* the ARP keys' voices (8.6 KB) */
static brk_break_t brk0;
static brk_break_t brk_cur[2];           /* the bank's break playing (pcm_a holds it), and the next one's: the render
                                          * keeps its own while the next is written */
static uint32_t n_synth;                 /* 0; 1 in a build with no bank: a synthesised break (brk_synth.c) */
static uint32_t n_breaks;                /* then the bank's valid slots */
static int32_t brk_next = -1;            /* a break chosen, waiting for the next bar (break_ask), or -1 */
static uint8_t wave_px[240];             /* the waveform's height per column, for the screen */
#define BLK_N 16u                        /* the slicer view's blocks: one per white key */
#define BLK_W 26u                        /* columns of waveform in a block */
static uint8_t blk_px[BLK_N][BLK_W];     /* each slice's waveform, 0..19 */
static uint8_t blk_n;                    /* blocks with a slice behind them */
static volatile uint8_t muted;
static volatile float meter_brk, meter_kick, meter_perc;   /* the MIXER's channels: the break, the kick, the snare
                                                           * and hat, before the chain */
static volatile float meter_l, meter_r;  /* the output's peaks as it leaves (after MASTER: 1 = full scale), falling
                                          * ~20 dB a second: the render writes, the header's meter reads */
static uint16_t click_at[4];             /* the render: this block's metronome clicks (their samples, the bar's first) */
static uint8_t click_hi[4];
static uint32_t nclick;
static float click_env, click_ph, click_inc;

static void wave_build(const brk_break_t *b)
{
    uint32_t x, i;
    for (x = 0; x < 240u; x++) {
        uint32_t a = b->len * x / 240u, z = b->len * (x + 1u) / 240u, pk = 0u;
        for (i = a; i < z; i++) {
            int32_t s = b->pcm[i] < 0 ? -b->pcm[i] : b->pcm[i];
            if ((uint32_t)s > pk)
                pk = (uint32_t)s;
        }
        wave_px[x] = (uint8_t)(pk * 24u / 32768u);
    }
    blk_n = (uint8_t)(b->nslices < BLK_N ? b->nslices : BLK_N);
    for (x = 0; x < BLK_N; x++) {
        uint32_t a = x < blk_n ? b->slice[x] : 0u, z = x < blk_n ? b->slice[x + 1] : 0u, c;
        for (c = 0; c < BLK_W; c++) {
            uint32_t i0 = a + (z - a) * c / BLK_W, i1 = a + (z - a) * (c + 1u) / BLK_W, pk = 0u;
            for (i = i0; i < i1; i++) {
                int32_t v = b->pcm[i] < 0 ? -b->pcm[i] : b->pcm[i];
                if ((uint32_t)v > pk)
                    pk = (uint32_t)v;
            }
            blk_px[x][c] = (uint8_t)(pk * 19u / 32768u);
        }
    }
}

/* a bank's slot i (0..), or 0 when absent or not sane (size: the bytes the bank may span) */
static const bank_slot_t *bank_check(const uint8_t *bank, uint32_t size, uint32_t i)
{
    const bank_header_t *h = (const bank_header_t *)bank;
    const bank_slot_t *s;
    if (!bank || h->magic != BANK_MAGIC || h->version != BANK_VERSION || i >= h->nslots || i >= BANK_SLOTS ||
        16u + 168u * (i + 1u) > size)
        return 0;
    s = (const bank_slot_t *)(bank + 16u + 168u * i);
    if (s->data_off + s->data_len > size || s->len > CH_PCM_MAX || s->data_len < (s->len + 1u) / 2u ||
        !s->nslices || s->nslices > BANK_SLICES || !s->bars || s->slice[s->nslices] != s->len || !s->bpm_x100)
        return 0;
    return s;
}

/* the custom break (PRD A-60): one break of the player's, a bank of one slot in the flash's data area, written over
 * USB from the site's break manager (app_sysex, ui/main.c). Present, it is break 1, loaded at power-on */
#define CU_BASE 0x97000u                 /* the data area's start, below the store objects (0xDA000 on) */
#define CU_SECTORS 14u                   /* 56 KB: a slot and CH_PCM_MAX samples of ADPCM */
#define CU_CAP (CU_SECTORS * 4096u)
static uint32_t n_user;                  /* 1: break 0 is the custom one (checked whole: cu_scan) */

static uint32_t crc32_of(const uint8_t *p, uint32_t n)   /* zlib's */
{
    uint32_t c = ~0u, k;
    while (n--) {
        c ^= *p++;
        for (k = 0; k < 8u; k++)
            c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
static void cu_scan(void)
{
    const uint8_t *p = plat_data(CU_BASE);
    const bank_header_t *h = (const bank_header_t *)p;
    n_user = p && h->nslots == 1u && h->data_size <= CU_CAP - 16u && bank_check(p, CU_CAP, 0u) &&
             crc32_of(p + 16, h->data_size) == h->crc32 ? 1u : 0u;
}

/* break i's slot and its bank: the custom break first, then the bank built into the image */
static const bank_slot_t *slot_of(uint32_t i, const uint8_t **bank)
{
    *bank = 0;
    if (i < n_user) {
        *bank = plat_data(CU_BASE);
        return bank_check(*bank, CU_CAP, 0u);
    }
    i -= n_user;
#if CH_HAVE_BANK
    if (i >= n_synth) {
        *bank = CH_BANK;
        return bank_check(CH_BANK, CH_BANK_SIZE, i - n_synth);
    }
#endif
    return 0;
}

/* the breaks: the custom one, the bank's (or, without a bank, a synthesised Amen) */
static void breaks_count(void)
{
    const uint8_t *bk;
    cu_scan();
    n_synth = n_breaks = 0u;
    while (n_breaks < BANK_SLOTS && slot_of(n_user + n_breaks, &bk))
        n_breaks++;
    if (!n_breaks)
        n_synth = n_breaks = 1u;
    n_breaks += n_user;
}

/* break i's name, for the screen before it is in */
static const char *break_name(uint32_t i)
{
    static char t[13];
    const uint8_t *bk;
    const bank_slot_t *s = slot_of(i, &bk);
    uint32_t k;
    for (k = 0; k < 12u; k++)
        t[k] = s ? s->name[k] : 0;
    t[12] = 0;
    return s ? t : brk0.name;
}

/* break i into pcm_a and the descriptor the render isn't using (whatever plays from pcm_a meanwhile is muted, see
 * break_poll); hand it to the render after */
static const brk_break_t *break_load(uint32_t i)
{
    const uint8_t *bk;
    const bank_slot_t *s = slot_of(i, &bk);
    brk_break_t *d = brk_get_break() == &brk_cur[0] ? &brk_cur[1] : &brk_cur[0];
    const brk_break_t *b = &brk0;
    uint32_t k;
    if (s) {
        adpcm_state_t st = {0, 0, 0};
        adpcm_decode(&st, bk + s->data_off, pcm_a, s->len);
        d->pcm = pcm_a;
        d->len = s->len;
        d->rate = s->rate;
        d->bpm_x100 = s->bpm_x100;
        d->bars = s->bars;
        d->nslices = s->nslices;
        for (k = 0; k <= s->nslices; k++)
            d->slice[k] = s->slice[k];
        for (k = 0; k < 12u; k++)
            d->name[k] = s->name[k];
        d->name[12] = 0;
        b = d;
    } else {                             /* a built-in style, played into RAM now */
        if (i >= n_user + n_synth)
            i = n_user;
#if !CH_HAVE_BANK                        /* (a bank build has no synthesised breaks: their code stays out) */
        if (brk_synth_style_len(i - n_user, CH_RATE) <= CH_PCM_MAX)
            brk_synth_style(pcm_a, CH_RATE, i - n_user, &brk0);
#endif
    }
    set.brk = (uint8_t)i;
    wave_build(b);
    return b;
}

static void song_scan(void);             /* (ui/song.c) */
/* a save of sz bytes loaded into the front of set (settings_defaults' before it): what came after it, as it was */
static void settings_grown(int sz)
{
    if (sz <= (int)offsetof(settings_t, arp_pl)) {   /* (a save from before 21 Dec 2026: the ARP page's three filters,
                                                      * crunch and drive become PlayLoop FM's) */
        arp_defaults(5u);
        set.arp_pl = 1u;
    }
    if (sz <= (int)offsetof(settings_t, snsamp))     /* (a save from before: the Amen's snare) */
        snare_sample(1u);
}

void app_init(void)
{
    brk_init();
    brk_fx_init();
    brk_fx_delay_buffer(dub_line, CH_DUB_LEN);
    kick_init();
    kick_rumble_buf(rum_line, CH_RUM_LEN);   /* (LOAF BREAKER's RUMBLE: its line in the pool) */
    perc_init();
    brk_fx_pad_buffer(pfx_mem);
    breaks_count();                      /* the custom break, the bank's (breaks/breaks.txt) */
    song_scan();                         /* (BREAK KAP FM-1: the songs there, ui/song.c) */
    settings_defaults();                 /* (what a shorter, older save doesn't reach keeps these) */
    {
        int sz = plat_store_size(OBJ_SETTINGS);
        if (sz < (int)SET_SIZE_MIN || sz > (int)sizeof set || plat_store_load(OBJ_SETTINGS, &set, (uint32_t)sz) != sz)
            set.magic = 0u;
        else
            settings_grown(sz);
    }
    if (set.magic != SET_MAGIC || set.tempo_x10 < 400u || set.tempo_x10 > 3000u || set.swing < 50u ||
        set.swing > 75u) {
        settings_defaults();
        if (n_breaks > n_synth)
            set.brk = (uint8_t)n_synth;  /* the bank's first break */
    }
    if (set.brk >= n_breaks || n_user)   /* a custom break: always the one at power-on */
        set.brk = 0u;
    if (plat_store_load(OBJ_PAT, &pats, sizeof pats) != (int)sizeof pats || pats.magic != PAT_MAGIC)
        pat_defaults();
    if (plat_store_load(OBJ_PEV, &pevs, sizeof pevs) != (int)sizeof pevs || pevs.magic != PEV_MAGIC)
        pev_defaults();
    if (plat_store_load(OBJ_PSN, &psn, sizeof psn) != (int)sizeof psn || psn.magic != PSN_MAGIC)
        psn_defaults();
    if (plat_store_load(OBJ_KMEM, &kmems, sizeof kmems) == (int)sizeof kmems && kmems.magic == KMEM_MAGIC1) {
        uint32_t n;                      /* (BKM1: KICK 12-20 were the eleven again; now their own) */
        for (n = KICK_PRESETS_ON; n < KICK_MEMS; n++)
            if (n != set.kslot)
                kmem_default(n);
        kmems.magic = KMEM_MAGIC;
    }
    if (kmems.magic != KMEM_MAGIC) {
        kmem_defaults();                 /* (none saved yet: the eleven, and the kick playing as its memory) */
        set.kslot %= KICK_MEMS;
        kmem_keep();
    }
    brk_set_break(break_load(set.brk));  /* boot: the audio isn't running yet */
    settings_apply();
    pat_apply();
}

/* ------------------------------------------------------- MIDI clock, Bluetooth --- */
#define PKT_RT(b) (0x0Fu | (uint32_t)(b) << 8)   /* a real-time byte as a USB-MIDI packet (CIN 0xF) */
#define MIDI_SLICE0 48u                  /* C3: slice 1 */
#define MIDI_PAD0 64u                    /* E4: black key 1 (to D5: black key 11) */
#define MIDI_BRK0 24u                    /* C1: break 1 (to B1: break 12) */
#define CC_K1 20u                        /* CC 20..23: K1..K4 turned (by as much as the value moves) */
#define CC_FX0 24u                       /* CC 24..39: the chain's slots 1..4, each SET 1, SET 2, SET 3, MIX */
#define MO_NOTES 1u                      /* set.midi_out: the panel's keys as notes */
#define MO_CC 2u                         /* the knobs as CC */
#define MO_PC 4u                         /* pattern and break changes as program changes */
static uint32_t midi_pad_held, midi_pad_down;   /* black keys by note (bit i: key i): held, and pressed since the
                                          * last frame (so a note shorter than a frame still presses the key) */
static int32_t midi_enc[4];              /* K1..K4 turned by CC 20..23 since the last frame */
static uint8_t cc_in[4], cc_out[4];      /* their last value + 1 (0: none yet; out starts from 64) */
static uint8_t mo_quiet;                 /* MIDI in acting: nothing sent back out for it */
static void break_ask(uint32_t i);       /* (with the UI) */
static void pattern_go(int32_t want);
static void midi_fx_cc(uint32_t i, uint32_t v);

static int midi_ch_ok(uint32_t st) { return !set.midi_ch || (st & 15u) + 1u == set.midi_ch; }
static uint32_t midi_dest(void);
/* a channel message out on the channel (OMNI: 1), when GLOBAL's CHANNEL part sends that kind */
static void midi_send3(uint32_t st, uint32_t a, uint32_t b, uint32_t kind)
{
    if (!(set.midi_out & kind) || mo_quiet)
        return;
    st |= set.midi_ch ? set.midi_ch - 1u : 0u;
    plat_midi_send(st >> 4 | st << 8 | (a & 0x7Fu) << 16 | (b & 0x7Fu) << 24, midi_dest());
}
static void midi_cc(uint32_t c, uint32_t v)   /* a CC in: K1..K4 turned, or a chain slot's setting */
{
    if (c >= CC_K1 && c < CC_K1 + 4u) {
        uint32_t i = c - CC_K1;
        if (cc_in[i])                    /* (the first only says where the fader is) */
            midi_enc[i] += (int32_t)v - (int32_t)(cc_in[i] - 1u);
        cc_in[i] = (uint8_t)(v + 1u);
    } else if (c >= CC_FX0 && c < CC_FX0 + 16u)
        midi_fx_cc(c - CC_FX0, v);
}
static void midi_k_out(uint32_t i, int32_t d)   /* K1..K4 turned on the panel: CC 20..23, a value moved by the turn */
{
    int32_t v = (cc_out[i] ? (int32_t)cc_out[i] - 1 : 64) + d;
    v = v < 0 ? 0 : v > 127 ? 127 : v;
    cc_out[i] = (uint8_t)(v + 1);
    midi_send3(0xB0u, CC_K1 + i, (uint32_t)v, MO_CC);
}
static int pc_launch(uint32_t n);        /* (ui/song.c: following a clock, a pattern on the bar) */
static void pc_song(uint32_t n);
static void midi_pc(uint32_t n)          /* program change in: 0..15 the pattern, 16..31 the break, 32..46 the song */
{
    if (n >= 32u)
        pc_song(n - 32u);
    else if (n < NPAT && pc_launch(n))
        ;
    else if (n < NPAT)
        pattern_go((int32_t)n);
    else if (n - 16u < n_breaks && n >= 16u)
        break_ask(n - 16u);
}
static void midi_slice(int s, int on);   /* (with the UI: they play as the keys, and REC records them) */
static void midi_drum(uint32_t lane);
#define MS_PER_SAMPLE (1000.0f / (float)BRK_SR)
#define CLKQ 64u
/* (times in plat_ms: the 1 kHz tick sends at that grain anyway, a beat of ticks averages the tempo, and the host
 * simulator keeps plat_ms in its own time) */
static volatile uint32_t clkq_due[CLKQ]; /* clock out: when each tick is due (plat_ms); the render writes them */
static volatile uint32_t clkq_w, clkq_r; /* and the 1 kHz tick sends them */
static volatile uint32_t sync_n16, sync_ms, sync_c;   /* clock in: the outside 16th begun, when, and a count */
static volatile uint8_t sync_hard;       /* the first beats after a start, with a SYNC OFFSET: there at once */
static uint32_t sync_seen;
static struct {
    uint32_t ring[24], i;                /* the last 24 ticks' times: a beat */
    uint32_t last, n;                    /* the last tick; ticks since the start (FA) */
    float bpm;                           /* the tempo they give, smoothed */
    uint32_t spp;                        /* the song position given (F2), in 16ths: where a continue starts */
    uint8_t run, port;                   /* started (FA / FB, not yet FC); where they come from */
    uint8_t cont;                        /* a continue: 16ths still to place the loop on */
    uint8_t hard;                        /* beats still to place at once (sync_hard) */
} ext;

static uint32_t midi_dest(void)
{
    return set.midi_to == 1u ? TO_USB : set.midi_to == 2u ? TO_BLE : TO_USB | TO_BLE;
}

static int ext_active(void)              /* following an outside clock: on, and ticks in the last half second */
{
    return set.clk_in && ext.i && plat_ms() - ext.last < 500u;
}

/* PLAY: the transport, and with clock out on, MIDI start / stop after it. HOME + PLAY (restart): back to bar 1,
 * and while playing a start again */
static void transport(int on, int restart)
{
    if (restart)
        brk_reset();
    else
        brk_play(on);
    if (set.clk_out && (on || !restart))
        plat_midi_send(PKT_RT(on ? 0xFAu : 0xFCu), midi_dest());
}

int app_ble_at_boot(void) { return !set.ble_off; }

/* main loop, every pass: MIDI in. With clock in on, ticks set the tempo (a beat's worth, smoothed) and every beat
 * the loop's phase (brk_sync, in the render); start, continue and stop drive the transport */
static void status_send(uint32_t to);    /* (ui/main.c: STATUS, BREAK KAP PADS's screen) */
void app_loop(void)
{
    uint32_t pkt;
    int port;
    static uint8_t bx[8], bn;            /* a SysEx from Bluetooth, as its USB-MIDI packets come (fm1-base passes them on;
                                          * USB's go to app_sysex): only STATUS's ask, F0 7D 43 48 07 F7, is answered */
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = pkt >> 8 & 0xFFu, t = plat_ms(), d1 = pkt >> 16 & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
        if (port == PORT_BLE && (pkt & 0xFu) >= 4u && (pkt & 0xFu) <= 7u) {
            uint32_t cin = pkt & 0xFu, m = cin == 4u ? 3u : cin - 4u, j, to = plat_midi_in_from();
            if (st == 0xF0u)
                bn = 0;
            for (j = 0; j < m; j++)
                if (bn < sizeof bx)
                    bx[bn++] = (uint8_t)(pkt >> (8u + 8u * j));
            if (cin != 4u) {
                if (bn == 6u && bx[0] == 0xF0u && bx[1] == 0x7Du && bx[2] == 0x43u && bx[3] == 0x48u && bx[4] == 7u &&
                    bx[5] == 0xF7u && to)
                    status_send(to);
                bn = 0;
            }
            continue;
        }
        if (st >= 0x80u && st < 0xF0u && !midi_ch_ok(st))
            continue;                    /* another channel's (GLOBAL's CHANNEL part: not OMNI) */
        mo_quiet = 1u;
        if ((st & 0xF0u) == 0xB0u)
            midi_cc(d1, d2);
        else if ((st & 0xF0u) == 0xC0u)
            midi_pc(d1);
        mo_quiet = 0u;
        if ((st & 0xE0u) == 0x80u) {     /* notes, on the channel: 48..63 (C3..D#4) the slices, held as the white keys;
                                          * 64..74 (E4..D5) the black keys; 24..35 (C1..B1) the breaks; 36 the kick,
                                          * 38 the snare, 42 / 44 / 46 the hat (a drum machine's) */
            uint32_t note = d1, on = (st & 0xF0u) == 0x90u && d2;
            mo_quiet = 1u;
            if (on && note >= MIDI_BRK0 && note < MIDI_BRK0 + 12u && note - MIDI_BRK0 < n_breaks)
                break_ask(note - MIDI_BRK0);
            mo_quiet = 0u;
            if (note >= MIDI_SLICE0 && note < MIDI_SLICE0 + 16u)
                midi_slice((int)(note - MIDI_SLICE0), (int)on);
            else if (note >= MIDI_PAD0 && note < MIDI_PAD0 + 11u) {   /* 64..74 (E4..D5): the black keys, held
                                          * as the panel's (input() reads them with the keys: every page's own) */
                uint32_t b = 1u << (note - MIDI_PAD0);
                if (on) {
                    midi_pad_held |= b;
                    midi_pad_down |= b;
                } else
                    midi_pad_held &= ~b;
            }
            else if (on && (note == 36u || note == 38u || note == 39u || note == 42u || note == 44u || note == 46u))
                midi_drum(note == 36u ? LANE_KICK : note == 38u ? LANE_SNARE : note == 39u ? LANE_CLAP : LANE_HAT);   /* (39: the clap) */
            continue;
        }
        if (!set.clk_in)
            continue;
        if (st == 0xF8u) {
            uint32_t old = ext.ring[ext.i % 24u];
            ext.ring[ext.i % 24u] = t;
            ext.i++;
            ext.last = t;
            ext.port = (uint8_t)port;
            if (ext.i > 24u && t != old) {
                float bpm = 60000.0f / (float)(t - old);   /* 24 ticks: a beat */
                if (bpm >= 40.0f && bpm <= 300.0f) {
                    ext.bpm = ext.bpm > 0.0f ? ext.bpm + (bpm - ext.bpm) * 0.25f : bpm;
                    brk_tempo(ext.bpm);
                    brk_fx_tempo(ext.bpm);
                    set.tempo_x10 = (uint16_t)(ext.bpm * 10.0f + 0.5f);   /* (shown; not a change to save) */
                }
            }
            if (ext.run) {               /* each beat: where the outside clock is, for the render (after a
                                          * continue, the next two 16ths too: it starts where the song is) */
                if (ext.n % 24u == 0u || (ext.cont && ext.n % 6u == 0u)) {
                    if (ext.cont)
                        ext.cont--;
                    sync_n16 = ext.n / 6u;
                    sync_ms = t;
                    sync_hard = set.sync_ofs && ext.hard;
                    if (ext.hard)
                        ext.hard--;
                    sync_c++;
                }
                ext.n++;
            }
        } else if (st == 0xF2u)          /* song position (16ths): where a continue starts */
            ext.spp = d1 | d2 << 7;
        else if (st == 0xFAu || st == 0xFBu) {   /* start: from the top; continue: from the song position */
            ext.n = st == 0xFBu ? ext.spp * 6u : 0u;
            ext.cont = (uint8_t)(st == 0xFBu && ext.spp ? 2u : 0u);
            if (st == 0xFAu)
                ext.spp = 0u;
            ext.run = 1u;
            ext.hard = 3u;
            brk_play(0);
            brk_play(1);
            muted = 0u;
        } else if (st == 0xFCu) {
            ext.run = 0u;
            brk_play(0);
        }
    }
}

/* 1 kHz: the clock ticks the render marked, each sent at its moment */
void app_tick(void)
{
    uint32_t now = plat_ms();
    while (clkq_r != clkq_w && (int32_t)(now - clkq_due[clkq_r % CLKQ]) >= 0) {
        plat_midi_send(PKT_RT(0xF8u), midi_dest());
        clkq_r++;
    }
}

/* a meter: this block's peak, or the last one falling (about 20 dB a second) */
static float meter(const float *x, uint32_t n, float last)
{
    float pk = 0.0f;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float a = x[i] < 0.0f ? -x[i] : x[i];
        if (a > pk)
            pk = a;
    }
    last *= 0.987f;
    return pk > last ? pk : last;
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float mono[APP_BLOCK], l[APP_BLOCK], r[APP_BLOCK], echo[APP_BLOCK], verb[APP_BLOCK];
    static float kick[APP_BLOCK], perc[APP_BLOCK];
    float gain = muted ? 0.0f : (float)master_q12 * (1.0f / 4096.0f) * 8300000.0f;
    brk_status_t st;
    uint32_t t0 = plat_ms(), done = 0u, total = n;
    if (sync_c != sync_seen) {           /* the outside clock's beat, and how long ago it came */
        float age = (float)(t0 - sync_ms) / MS_PER_SAMPLE;
        uint32_t c = sync_c;
        if (age >= (float)BRK_SR * 0.25f ||
            brk_sync_to(sync_n16, age - (float)set.sync_ofs / MS_PER_SAMPLE, sync_hard))
            sync_seen = c;
    }
    while (n) {
        uint32_t m = n < APP_BLOCK ? n : APP_BLOCK, i;
        brk_sends(echo, verb);           /* the slices' throws into the delay and the reverb */
        brk_render(mono, m);
        {                                /* the MIXER's BREAK fader (eased: no zipper), on the break and its throws */
            static float lvl = 1.0f;
            float want = (float)set.brk_level * 0.01f;
            for (i = 0; i < m; i++) {
                lvl += (want - lvl) * 0.002f;
                mono[i] *= lvl;
                echo[i] *= lvl;
                verb[i] *= lvl;
            }
            meter_brk = meter(mono, m, meter_brk);
        }
        if (set.clk_out) {               /* clock out: each tick due as its sample plays (a block from now) */
            uint16_t off[16];
            uint32_t k, nt = brk_clock_ticks(off, 16u);
            for (k = 0; k < nt && clkq_w - clkq_r < CLKQ; k++) {
                clkq_due[clkq_w % CLKQ] = t0 + (uint32_t)((float)(done + off[k] + total) * MS_PER_SAMPLE + 0.5f);
                clkq_w++;
            }
        }
        done += m;
        {                                /* the drums: on the steps of the bar their lanes have, at their samples */
            uint16_t off[8], ka[8], pa[8];
            uint8_t idx[8], who[8];
            uint32_t k, ne = brk_step_events(off, idx, 8u), nk = 0u, np = 0u;
            uint32_t lk = lane_now[LANE_KICK], ls = lane_now[LANE_SNARE], lh = lane_now[LANE_HAT],
                     lc = lane_now[LANE_CLAP], ho = hat_open_now;
            nclick = 0u;
            for (k = 0; k < ne; k++) {
                if (set.click && !(idx[k] & 3u) && nclick < 4u) {   /* the metronome: each beat, the bar's first higher */
                    click_at[nclick] = off[k];
                    click_hi[nclick++] = idx[k] == 0u;
                }
                uint32_t w = (ls >> idx[k] & 1u) << PV_SNARE | (lc >> idx[k] & 1u) << PV_CLAP |
                             (lh >> idx[k] & 1u) << PV_HAT |
                             (lh >> idx[k] & ho >> idx[k] & 1u) << PV_STAB;   /* (open: the hat's bit and PV_STAB's) */
                if (lk >> idx[k] & 1u)
                    ka[nk++] = off[k];
                if (w) {
                    pa[np] = off[k];
                    who[np++] = (uint8_t)w;
                }
            }
            kick_render(kick, m, ka, nk);
            perc_render(perc, m, pa, who, np);
            meter_kick = meter(kick, m, meter_kick);
            meter_perc = meter(perc, m, meter_perc);
            for (i = 0; i < m; i++)
                kick[i] += perc[i];
        }
        brk_status(&st);
        /* the break through the DJ filter, the drums joining it into the chain (or around it) */
        brk_fx_process(mono, set.drums_chain ? kick : 0, echo, verb, set.drums_chain ? 0 : kick, l, r, m, st.pads);
        if (nclick || click_env > 1e-3f) {   /* the metronome's click: dry, over everything, both sides */
            uint32_t j = 0u;
            for (i = 0; i < m; i++) {
                float x;
                if (j < nclick && click_at[j] <= i) {
                    click_env = 1.0f;
                    click_ph = 0.0f;
                    click_inc = (click_hi[j] ? 2400.0f : 1500.0f) / (float)BRK_SR;
                    j++;
                }
                x = (float)set.click * 0.006f * click_env * brk_sin_turns(click_ph);   /* (100 %: 0.6) */
                click_ph += click_inc;
                if (click_ph >= 1.0f)
                    click_ph -= 1.0f;
                click_env *= 0.9982f;    /* (~12 ms to -20 dB) */
                l[i] += x;
                r[i] += x;
            }
            if (click_env < 1e-3f)
                click_env = 0.0f;
        }
        {                                /* the header's meter: as it leaves, after MASTER */
            float out = gain * (1.0f / 8388608.0f), a = meter(l, m, 0.0f) * out, b = meter(r, m, 0.0f) * out;
            meter_l = a > meter_l * 0.987f ? a : meter_l * 0.987f;
            meter_r = b > meter_r * 0.987f ? b : meter_r * 0.987f;
        }
        for (i = 0; i < m; i++) {
            lr[2u * i] = (int32_t)(l[i] * gain);
            lr[2u * i + 1u] = (int32_t)(r[i] * gain);
        }
        lr += 2u * m;
        n -= m;
    }
}

/* (the audio interrupt, right after a render that took over 90 % of its time: PRD E-7) */
void app_overload(void) { brk_fx_overload(); }

void app_panic(void)
{
    muted = 1u;
    brk_play(0);
}

/* ----------------------------------------------------------------------- UI --- */
#include "ui/common.c"
#include "ui/fx.c"
#include "ui/pads.c"
#include "ui/keys.c"
#include "ui/bta.c"
#include "ui/global.c"
#include "ui/arp.c"
#include "ui/seq.c"
#include "ui/kick.c"
#include "ui/perc.c"
#include "ui/mixer.c"
#include "ui/song.c"
#include "ui/screen.c"
#include "ui/demo.c"
#include "ui/main.c"
