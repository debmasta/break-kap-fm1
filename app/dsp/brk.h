/* SPDX-License-Identifier: MPL-2.0 */
/* CHOPPAH's break engine: a loop cut into slices, played in time by a 16th-note sequencer, rearranged by a
 * generator and mangled by performance pads. No platform code: it builds with plain gcc (tests/engine) as well as
 * for the FM-1 (an -O2 unit, fm1.toml o2) and the browser.
 *
 * Threads: the brk_* setters are called from the main loop (the UI), brk_render from the audio interrupt. Key
 * presses go through a lock-free single-producer queue; parameters are single words written whole. */
#pragma once
#include <stdint.h>
#include "grain.h"

#define BRK_SR 44100u                    /* the render's rate */
#define BRK_STEPS_PER_BAR 16u
#define BRK_MAX_SLICES 32u
#define BRK_MAX_STEPS 64u                /* a pattern: up to four bars of 16ths */
#define BRK_NO_SLICE (-1)

/* the black keys, left to right (PRD 5.1) */
enum { PAD_ROLL8, PAD_ROLL16, PAD_ROLL32, PAD_REVERSE, PAD_FREEZE, PAD_HALF, PAD_TAPESTOP, PAD_GATE, PAD_RANDOM,
       PAD_FILTER, PAD_DUB, BRK_NPADS };

/* a break in RAM: mono int16 PCM at its own rate, its tempo, and where its slices start (sample offsets, rising,
 * slice[nslices] = len) */
typedef struct {
    const int16_t *pcm;
    uint32_t len;
    uint32_t rate;                       /* Hz */
    uint32_t bpm_x100;                   /* the tempo it was played at, 13690 = 136.90 BPM */
    uint32_t bars;                       /* whole bars in the loop (1..4) */
    uint32_t nslices;                    /* 1..BRK_MAX_SLICES */
    uint32_t slice[BRK_MAX_SLICES + 1];
    char name[13];
} brk_break_t;

/* one step of a pattern (PRD B-21); slice BRK_NO_SLICE follows the loop */
typedef struct {
    int8_t slice;
    uint8_t on;
    int8_t pitch;                        /* semitones */
    uint8_t flags;                       /* STEP_REVERSE ... */
    uint8_t ratchet;                     /* 1..4 */
    uint8_t prob;                        /* 0..100 */
    uint16_t pads;                       /* the pads held on this step (REC wrote them): bit PAD_* (BREAK KAP FM-1) */
} brk_step_t;
#define STEP_REVERSE 1u
#define STEP_KEY 2u                      /* (BREAK KAP FM-1, PRD A-88) the step plays its slice as its white key, its settings and all
                                          * (pitch, length, start, mode, CLOUD), as if pressed there */
#define STEP_KEYHOLD 4u                  /* ... the key held on from the step before (REC: held over it) */

typedef struct {
    float complexity, anchor, roll, fill;    /* 0..1 (PRD A-10) */
    uint32_t phrase_bars;                     /* 0 off, 2, 4, 8, 16 */
} brk_gen_t;

/* the pads' own settings, tuned with K1-K4 while a pad is held (PRD 5.1) */
#define BRK_ROLL_DIVS 8u                 /* 1/4 1/8 1/16 1/32 1/64 1/8T 1/16T 1/32T */
#define BRK_GATE_DIVS 3u                 /* 1/8 1/16 1/32 */
typedef struct {
    uint8_t roll_div[3];                 /* each roll pad's rate (0..BRK_ROLL_DIVS-1): 1/8, 1/16, 1/32 by default */
    uint8_t frz_len;                     /* freeze loop: 0 the whole slice, 1 half, 2 a quarter, 3 an eighth */
    uint8_t gate_div;                    /* 0..BRK_GATE_DIVS-1 */
    uint8_t roll_level;                  /* the roll's repeats, % of full: 5..100, ghost notes low (0, in older saves:
                                          * 100) */
    uint8_t rsv[2];
    float roll_decay;                    /* -0.9..0.9: > 0 each repeat this much quieter, < 0 louder (a swell up to
                                          * full) */
    float roll_pitch;                    /* -12..+12 semitones a repeat (the sum held to +-36) */
    float rev_speed;                     /* 0.5..2 */
    float frz_pitch;                     /* -12..+12 semitones */
    float half_speed;                    /* 0.25..0.75 */
    float stop_beats;                    /* tape stop: 0.25..4 beats down */
    float spin_steps;                    /* and 0.25..8 16ths back up */
    float gate_len;                      /* 0.1..0.9 of each gate */
    float rnd_amount;                    /* 0..1: the chance a step plays a random slice */
    float rnd_pitch;                     /* 0..12 semitones of random pitch */
} brk_padset_t;
extern const char *const BRK_ROLL_DIV_NAME[BRK_ROLL_DIVS];
/* (BREAK KAP FM-1, 25 Dec 2026, from CHOPPAH 2.0) the HALF pad's other mode, STRETCH: the break in slow motion, its
 * pitch kept, 2x..32x; the FREEZE pad's, GLITCH: the bar in parts on the grid, each with its own treatment */
#define BRK_STR_RATES 9u                 /* 2 3 4 6 8 12 16 24 32 */
#define BRK_STR_TIMES 8u                 /* OFF, 1/16 .. 4 bars */
#define BRK_GLT_GRIDS 3u                 /* 1/16 1/8 1/4 */
extern const uint8_t BRK_STR_RATE[BRK_STR_RATES];
extern const char *const BRK_STR_TIME_NAME[BRK_STR_TIMES];
typedef struct {
    uint8_t half_mode;                   /* 0 HALF, 1 STRETCH */
    uint8_t str_rate;                    /* BRK_STR_RATE */
    uint8_t str_time, str_back;          /* how long down to the rate, and (let go) back up, bouncing */
    uint8_t frz_mode;                    /* 0 FREEZE, 1 GLITCH */
    uint8_t glt_grid, glt_amt, glt_pat;  /* a part's length; 0..100 % of them treated; which pattern, 0..31 */
} brk_padmode_t;
enum { GK_CLEAN, GK_STUTTER, GK_STUTTER2, GK_CRUSH, GK_BEND_DOWN, GK_BEND_UP, GK_REVERSE, BRK_GK };

/* the white keys' own settings, tuned with K1-K4 while a key is held (PRD B-10a). Held, a key loops a window that
 * starts in its slice: LENGTH slices long (1/8 .. 16 of them), from START sixteenths into the slice, at PITCH, in
 * MODE. The loop restarts every LENGTH on the tempo's grid, playing or stopped. */
#define BRK_KEYS 16u
#define BRK_KEY_LENS 10u                 /* 1/8 1/4 1/2 1 2 4 8 16 slices, then 1.5 and 3 (3/16 and 3/8 of the bank's
                                          * 2-bar breaks, 16 slices each: the jungle chops: added 14 Nov 2026 at the end so saved lengths keep theirs;
                                          * LENGTH turns through them in order, BRK_KEY_ORDER) */
enum { KEY_LOOP, KEY_PINGPONG, KEY_REVERSE, KEY_ONESHOT, KEY_CLOUD, BRK_KEY_MODES };   /* CLOUD (BREAK KAP FM-1,
                                          * PRD A-85): held, a grain cloud of the window (grain.h), LENGTH its zone,
                                          * START its spot; brk_cloud its sound */
typedef struct {
    uint8_t len;                         /* 0..BRK_KEY_LENS-1: 3 = one slice */
    int8_t pitch;                        /* -12..+12 semitones */
    uint8_t start;                       /* 0..15: sixteenths of the slice in */
    uint8_t mode;                        /* KEY_* */
} brk_keyset_t;                          /* 4 bytes: written to the render as one word */
extern const float BRK_KEY_SLICES[BRK_KEY_LENS];
extern const uint8_t BRK_KEY_ORDER[BRK_KEY_LENS];   /* the lengths shortest first: 0 1 2 3 8 4 9 5 6 7 */

/* each slice's own effect (PRD B-32), whenever that slice plays (the loop, a key, a roll): a filter, crunch, drive or
 * ring mod on the slice alone, or a throw of it into the FX chain's delay (ECHO) or reverb (VERB); and its own level.
 * amount, tone and level are 0..100 */
enum { SLX_OFF, SLX_LOPASS, SLX_HIPASS, SLX_CRUNCH, SLX_DRIVE, SLX_RING, SLX_ECHO, SLX_VERB, BRK_SLX };
extern const char *const BRK_SLX_NAME[BRK_SLX];
typedef struct {
    uint8_t type;                        /* SLX_* */
    uint8_t amount;                      /* LO-PASS: darker; HI-PASS: thinner; CRUNCH, DRIVE: more; RING: its pitch;
                                          * ECHO, VERB: the send */
    uint8_t tone;                        /* the filters' resonance; RING's mix */
    uint8_t level;                       /* the slice's level */
} brk_slicefx_t;                         /* 4 bytes: a word to the render */
extern const char *const BRK_KEY_MODE_NAME[BRK_KEY_MODES];
extern const char *const BRK_GATE_DIV_NAME[BRK_GATE_DIVS];

/* what the UI shows (a copy, read any time) */
typedef struct {
    int32_t step;                        /* in the pattern, -1 stopped before the first */
    int32_t slice;                       /* sounding, -1 none */
    uint32_t bar;
    float pos;                           /* the playhead in the break's samples */
    uint32_t pads;                       /* bit PAD_*: active */
    uint8_t playing;
    uint8_t roll_div;                    /* the roll's rate (BRK_ROLL_DIVS), while one is held */
    uint16_t roll_n;                     /* repeats since the roll began */
    int32_t roll_slice;                  /* the slice the roll repeats, -1 none */
    float tape;                          /* tape speed: 1 running .. 0 stopped */
    float gate;                          /* the gate's level now, 0..1 */
    float phase;                         /* how far into the step, 0..1 */
    int32_t key;                         /* the white key looping (its slice), -1 none */
    float key_lo, key_w;                 /* its window: from key_lo, key_w samples of the break (it may run on round
                                          * the break's end) */
    float key_phase;                     /* how far into this repeat, 0..1 */
    uint16_t key_n;                      /* repeats since the key went down */
    uint8_t key_rev;                     /* this repeat plays backwards */
    int8_t bar16;                        /* the step's place in the bar, 0..15 (as brk_step_events), -1 none yet */
    uint8_t cloud;                       /* a key's grain cloud sounds (BREAK KAP FM-1) */
    uint16_t grain[GRAIN_N];             /* its grains along the key's window, 1..65535 (0: silent) */
    float stretch;                       /* STRETCH's ratio now, 1: none */
    uint8_t glt, glt_kind;               /* GLITCH: a part plays, its treatment (GK_*) */
} brk_status_t;

void brk_init(void);
void brk_set_break(const brk_break_t *b);   /* main loop; takes effect at once (call stopped, or at a bar) */
void brk_mute(int on);                   /* the break silent (an 8 ms fade), the clock and the steps running on */
void brk_swap_break(const brk_break_t *b);   /* b takes over at the next step (stopped: the next render), its
                                          * voices clean, and the mute ends. Swapping while the old break
                                          * plays muted lets the main loop rewrite its PCM meanwhile */
const brk_break_t *brk_get_break(void);

void brk_play(int on);
void brk_reset(void);                    /* to the pattern's first step (the next step played is step 0) */
void brk_tempo(float bpm);               /* 40..300 */
float brk_get_tempo(void);
void brk_pitch(float semitones);         /* -24..+24, on top of the tempo's repitch */
/* how pitch sounds (PRD E-9): SPEED, the classic repitch (up is shorter, down longer), or KEEP LENGTH: the voices
 * run at the tempo's speed and two overlapping grains of grain_ms (10..80) read them at the pitch, so a slice keeps
 * its length. Applies to every pitch in semitones (OCT, steps, a key's, the roll's and the freeze's); the tempo's
 * repitch, HALF, REVERSE's speed and the tape stop stay speed. mode 0 SPEED, 1 KEEP LENGTH, 2 RESAMPLE: as KEEP LENGTH,
 * and the tempo no longer changes the break's pitch either */
void brk_pitch_mode(int mode, float grain_ms);
void brk_padmode(const brk_padmode_t *m);   /* main loop: a pad held keeps its mode until let go */
void brk_swing(float s);                 /* 0.5 straight .. 0.75 */
/* the gate (PRD B-30): how much of each slice the loop plays sounds, 0.05..1 (1: all of it). A slice gated at g
 * fades out once it has played g of its own length (at whatever speed), so it follows the tempo and the pitch. For
 * the loop's slices, ratchets and the RANDOM pad; key loops and rolls have their own lengths */
void brk_gate(float g);
/* the snap (PRD B-31): where a white key pressed while playing begins, in slices of the break: 0 at once, else at the
 * next point of a grid that many slices apart from the pattern's start (1/8 .. 4; 0.5 is the next 16th on a 2-bar
 * break of 16 slices, the default). Whole steps follow the swing; less than a step is timed straight */
void brk_snap(float slices);

/* the white keys: a press plays slice s at the next snap point (brk_snap; at once when stopped: free play); held, it
 * loops its window (brk_keyset) until released, the last key pressed winning */
void brk_key(int slice, int down);
void brk_keyset_defaults(brk_keyset_t *k);   /* one slice, no pitch, from the slice's start, LOOP */
void brk_keyset(uint32_t key, const brk_keyset_t *k);   /* main loop; the next repeat follows it */
void brk_slicefx_defaults(brk_slicefx_t *f);   /* off, level 100 */
void brk_slicefx(uint32_t slice, const brk_slicefx_t *f);   /* main loop; the slice's next hit follows it */
/* the render, before brk_render: where it writes the slices' throws (ECHO, VERB) for the effects; 0: none */
void brk_sends(float *echo, float *verb);
void brk_pad(int pad, int down);
void brk_gen(const brk_gen_t *g);
void brk_padset_defaults(brk_padset_t *p);
void brk_cloud(const grain_set_t *g);   /* the CLOUD keys' sound (a word; main loop) */
/* REC's pads as played (BREAK KAP FM-1, PRD A-86): the pattern's pads held by hand, each when it began and for how long, in
 * 16ths of a step (not rounded to steps): an interval a word, bits 0-8 its start (0..511), bits 9-18 its length (1..512), bits
 * 19-22 its pad. steps: the pattern's length (its ticks: steps * 16, the intervals round its end). Main loop */
#define BRK_PEV_N 46u
#define BRK_PEV(start, len, pad) ((uint32_t)(start) | (uint32_t)(len) << 9 | (uint32_t)(pad) << 19)
void brk_padev(const uint32_t *iv, uint32_t n, uint32_t steps);
uint32_t brk_padev_ids(void);            /* render: the ids held at this block (bits 16 on: the ARP page's effects) */
void brk_cloud_defaults(grain_set_t *g);
void brk_padset(const brk_padset_t *p);  /* main loop; the render follows it at once, also while a pad is held */
void brk_seed(uint32_t seed);

/* the pattern: the break's own length in steps, all "follow, on" by default (the app's sequencer writes it) */
void brk_step_set(uint32_t i, const brk_step_t *s);
void brk_step_get(uint32_t i, brk_step_t *s);
void brk_randomize(void);                /* writes random slices into the pattern (PRD A-11) */

/* MIDI clock (PRD N-1, N-2). Out: while playing, the render marks MIDI's 24 ticks a beat (straight, whatever the
 * swing; the first on step 0): brk_clock_ticks, called after brk_render in the same context, gives the sample offsets
 * of the last render's. In: brk_sync, called from the render before brk_render, says the outside clock's 16th n16
 * (counted from its start) began age samples ago; the loop eases its steps onto it (or jumps, when far off). The
 * tempo itself comes from brk_tempo. */
uint32_t brk_clock_ticks(uint16_t *off, uint32_t max);
void brk_sync(uint32_t n16, float age);
/* (BREAK KAP FM-1) the same; age may be negative (that 16th still to come: the loop kept behind the clock), and hard:
 * a loop more than a 32nd of a step off goes there at once, to the sample, instead of over several beats. 0: the loop's
 * first step still to come, say it again after the next render */
int brk_sync_to(uint32_t n16, float age, int hard);
/* (BREAK KAP FM-1) the loop's other bar, from the step playing (bar 1 <-> 2; the clock counts on): a pattern launched
 * on a bar starts on its first */
void brk_other_bar(void);
/* the steps begun in the last render (called after brk_render, in its context): their sample offsets, and each one's
 * place in the bar (0..15, counted from the reset like the outside clock's, whatever the loop's length). The kick's
 * lane (kick.h) plays from these. */
uint32_t brk_step_events(uint16_t *off, uint8_t *idx, uint32_t max);

/* audio interrupt: n mono frames into out[] (-1..1 floats). The FX and the output stage are the caller's
 * (brk_fx.h) */
void brk_render(float *out, uint32_t n);
void brk_status(brk_status_t *st);
uint32_t brk_renders(void);              /* renders so far: two more since brk_set_break(0) = the old break let go */

/* the host tests' view */
uint32_t brk_step_len_samples(void);
