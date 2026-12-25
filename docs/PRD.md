# CHOPPAH — Amen Chopper firmware for the M-VAVE FM-1

**Product requirements document** · v0.1 · 30 Oct 2026 · Owner: Laurens (Sylverline)
Status: draft for review · Working name: CHOPPAH (repo `fm1-break-choppah`) · Repo docs: `docs/PRD.md`

---

## 1. Summary

CHOPPAH turns the M-VAVE FM-1 into a dedicated breakbeat chopper: load the Amen (or any break), cut it
into slices, and play, sequence, randomise and mangle it live with remix effects and DSP. It has to match
everything the **Amen Break Generator** app does (§4), then go further with a **Performance mode** (§5)
built for jungle / drum & bass / breakcore sets: momentary FX on the black keys, rolls and stutters,
tape stops, scratch scrub, per-step locks and pattern chaining.

The firmware is built on **fm1-base** (MPL-2.0) and **felucca-bsp**: the same platform as AMB-1, LOOM-8
and CTL-1. It has a host simulator and a browser emulator, and installs through the USB update path with
a safe mode and a route back to stock firmware.

### 1.1 Goals

1. **Parity:** every feature of Amen Break Generator (Revived), mapped onto the FM-1 panel.
2. **Performance:** a hands-on chop-and-FX mode that's playable live without looking at the screen.
3. **Sound:** a crunchy, 90s-sampler character (repitch, not time-stretch, by default) with clean
   headroom: no clicks at slice edges and no dropouts.
4. **The breaks:** a desktop tool that slices, levels and encodes the breaks built into the firmware
   (`breaks/breaks.txt`), and one break of your own beside them (A-60, back 14 Nov 2026: the site's break manager).
5. **Safe to install:** never brick the device; always a way back to stock.

### 1.2 Non-goals (v1)

- A general-purpose sampler or multitrack groovebox (X0X, LOOM-8 and zp12 already do that).
- Synth engines (FM, 303, reese). A bass layer is listed under Future (§12).
- Wi-Fi. (Bluetooth MIDI came in 30 Oct 2026, A-71: its ~40 KB of flash cost one recorded break.)
- Recording audio from a microphone. The FM-1 has no audio input.

### 1.3 Target users

- **Laurens as DJ / live performer:** jungle and DnB sets, B2B with CDJs, needs MIDI clock sync.
- **Beat-makers:** want a pocket Amen chopper to sketch patterns and record them into a DAW over USB.
- **The FM-1 community:** installs from a web page; reads the manual.

---

## 2. Hardware and platform constraints

| Item | Value | Source / implication |
| --- | --- | --- |
| SoC | JieLi AC791N (WL82), pi32v2 core, single-precision FPU, **second core available** | fm1-base `plat_cpu2_*`; FX chain can move to core 2 |
| Audio | 44.1 kHz, stereo, 24-bit render, 256-frame blocks (5.8 ms) | `app_render(lr, n, master_q12)` |
| App flash slot | 581 KB | code + built-in assets |
| RAM | 96 KB `.data`/`.bss` + **336 KB pool** for big buffers | PCM decode buffers live in the pool (§8.2) |
| Sample flash | Data area 0x97000–0xDFFFF (292 KB, shared with store objects), XDATA0 16 KB, XDATA1 92 KB → **≈ 356 KB for the bank** (0x97000–0xD9FFF + XDATA1, §8.2) | Sector bytes 0xF00–0xF07 must stay erased in XDATA windows |
| Screen | 240 × 240 colour TFT, ~60 fps UI frame | |
| Keys | 27 silicone keys F3–G5: **16 white, 11 black**, each with an LED; velocity and pressure via `APP_TOUCH` (experimental) | 16 white = 16 slices/steps; 11 black = FX pads |
| Buttons (14) | FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY (red/green), REC, OCT−, OCT+ | |
| Encoders (7) | SELECT, ALGORITHM, PRESETS, K1–K4 (detented, endless) | |
| Pot | MASTER volume | |
| MIDI | USB-MIDI in/out, TRS MIDI **in only**, Bluetooth MIDI in/out | clock out over USB and Bluetooth |
| USB audio | FM-1 as a USB audio input (the master output, recordable in any DAW) | covers "record to WAV" (§4.6) |
| Store | Torn-write-safe objects of ≤ 3840 bytes each (A/B sectors) | patterns split across objects |
| Update | USB-MIDI SysEx OTA; single bank; fm1-base safe mode after two failed boots; stock restore from the web installer | §10 |

---

## 3. Panel map (overview)

The panel works in two layers. **Keys** are always the instrument; **buttons** pick what K1–K4 edit.

| Control | Default role |
| --- | --- |
| **White keys 1–16** | Slices 1–16 (live trigger, quantised to the step grid while playing; immediate while stopped); in SEQ, the 16 steps |
| **Black keys 1–11** | Performance FX pads (momentary; §5.1) |
| **PLAY** | Play / pause (green playing, red when the looper records) |
| **HOME** | Main screen; **hold HOME + PLAY** = reset to bar 1; **HOME + SELECT** = tempo |
| **REC** | Looper: record → loop → overdub → loop (§4.3); hold = clear |
| **SEQ** | Step sequencer edit |
| **ARP** | EFFECT PADS: an FX-library effect on each black key, the white keys play slices (B-55); SEL + ARP: randomize (the generator is HOME's second part since 3 Nov 2026) |
| **EDIT** | Break / slice editor |
| **FX** | DSP effects page (§4.5) |
| **ENV** | Slice envelope and gate |
| **LFO** | Modulation (filter / flanger / ring-mod rate, tempo-synced) |
| **GLO** | Global: MIDI, clock, swing, master bus, settings |
| **SEL** | Shift: second page of the current screen; with a key, alternative functions |
| **OCT− / OCT+** | Pitch/speed down / up (hold to accelerate); both = reset to 0 |
| **SAVE** | Save pattern and kit; hold = save as / revert |
| **SELECT enc** | Scroll / value; with HOME held, tempo |
| **ALGORITHM enc** | Break select (1–8 slots + built-ins) |
| **PRESETS enc** | Pattern select (queued to the next bar); each pattern keeps the ARP page's effects as they were when it was left and brings them back (BREAK KAP FM-1, 21 Dec 2026: `psn`, OBJ_PSN at 0xD4000, saved by SAVE); **SEL + SEQ** copies the pattern playing (steps, lanes, kick, what REC played, its ARP effects) into the next one and goes there (SEL + SAVE undoes it) |
| **K1–K4** | Parameters of the current page (labels on screen) |
| **MASTER** | Volume |

**Hold any button for 1 s** for a help card (fm1-base pattern), so the panel explains itself.

---

## 4. Feature set A: Amen Break Generator parity

Each requirement has an ID, priority (**P0** must ship in v1.0, **P1** should, **P2** nice to have) and
acceptance criteria.

### 4.1 Break playback and slice triggering

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-1 | Play a break as a tempo-locked loop. Default repitch mode: playback rate = target BPM / break's native BPM | P0 | Amen at 136.9 native plays in time at 60–220 BPM; ±1 sample drift per 64 bars max |
| A-2 | Break library: the built-in breaks (8, `breaks/breaks.txt`) | P0 | ALGORITHM switches breaks, quantised to the next bar. *Done 3 Nov 2026: the name shows at once (amber in the header, "NEXT BREAK"); in the bar's last 16th the break is muted (the clock, the drums and the steps run on), the next one decoded over the same PCM buffer, and the engine swaps it in on the next step, the bar's first (`brk_mute`, `brk_swap_break`); stopped, at once. Engine test test_swap; scenario breaks.txt* |
| A-3 | **16 slice trigger keys** (white keys), synced to tempo: a press plays that slice at the next step (1/16 grid) | P0 | Max quantise latency = 1 step; trigger jitter < 1 ms |
| A-4 | **Free-play mode:** while stopped, keys play slices immediately (unquantised) | P0 | Key-to-sound < 10 ms |
| A-5 | Slice count per break: 8, 16 (default) or 32; equal grid or transient-detected markers from the prep tool | P0 | Markers survive reboot |
| A-6 | Click-free slice edges: 1–3 ms fades at slice start/stop and on every cut | P0 | No audible clicks on rapid retriggers at 1/32 |
| A-7 | Reload the last break, pattern, tempo and settings at power-on | P0 | State identical after power cycle |
| A-8 | Velocity from keys scales slice volume (`APP_TOUCH`) | P2 | Off by default; GLO toggle |

### 4.2 Randomising algorithm (generator)

Based on the behaviour of BB Gen / X0X's break part and ABG's "randomizing algorithm".

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-10 | **Generator** (HOME's second part, HOME again; the ARP page until 3 Nov 2026) rearranges slices as the loop plays. Parameters: **COMPLEXITY** (chance of jumping instead of playing the next slice), **ANCHOR** (keep kick/snare slices on 1 and 3), **ROLL** (repeat or neighbour-slice chance), **FILL** (rule-breaking in the last bar of a phrase) | P0 | COMPLEXITY 0 = straight loop, bit-exact with plain playback |
| A-11 | **RANDOMIZE** one-shot: SEL+ARP writes a new random pattern into the current sequence | P0 | Undo with a second SEL+ARP within 4 s |
| A-12 | Phrase length 2/4/8/16 bars (fills land on the phrase's last bar) | P1 | |
| A-13 | Deterministic seed per pattern (same seed → same variations), and a "lock" so a pattern you like can be recalled | P1 | |
| A-14 | Retrigger chances per bar: 2×, 3×, 4×, 8× | P1 | |

### 4.3 Looper

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-20 | **Looper repeats the last 16 steps** of what was played (keys, generator and FX pad moves, as events, not audio) | P0 | REC tap: the next 16 steps loop exactly |
| A-21 | **Overdub:** REC again adds new key presses on top of the loop | P0 | |
| A-22 | Loop length 4, 8, 16, 32 or 64 steps (GLO) | P1 | |
| A-23 | Commit loop to the current pattern (SAVE while looping) | P1 | Pattern replays the loop identically |
| A-24 | Undo last overdub layer | P2 | |

### 4.4 Live remix effects (transport-locked)

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-30 | **FREEZE:** hold the current slice (or 1/8, 1/16 loop of it) while transport keeps counting; release rejoins where the loop would be | P0 | Rejoin lands on the correct step |
| A-31 | **Step randomisation:** each step plays a random slice while held | P0 | |
| A-32 | **Auto-retrigger:** repeat the current slice at a rate (1/8, 1/16, 1/32, triplets) while held | P0 | |
| A-33 | **Slice re-trigger:** re-fire the slice playing now from its start | P0 | |
| A-34 | **RMX mode:** generator on/off as a latch; the playhead follows the loop's own position, so dropping out returns in phase | P0 | |
| A-35 | **REVERSE as a gate:** reverse playback while held (not a toggle) | P0 | |
| A-36 | **Pitch / speed ±** on OCT−/OCT+: semitone steps; holding accelerates; both buttons reset | P0 | ±24 semitones; fine mode with SEL (±100 cents) |
| A-37 | **Pause** (PLAY) and **reset** (HOME+PLAY) | P0 | |
| A-38 | **Tap tempo** (2 Nov 2026 on SEL; since 3 Nov 2026 on **ENV**, a page of its own taking the whole screen: the tempo on a seven-segment LED display drawn from bevelled bars (crisp, no scaled font; unlit segments a ghost), a metronome swinging in time (~25 frames a second; its bob lit on each beat, white on the bar's first), a ripple from its pivot on each tap, the run's taps; ENV again or any white key taps, the keys flash on the beat; K1 tempo, K2 0.1, K3 half / double, K4 the metronome's click level (OFF, 5 … 100 %): a 1.5 kHz tick on each beat while playing, 2.4 kHz on the bar's first, ~12 ms, dry after the chain, in a spare settings byte): the tempo from the second tap, the mean of the last eight; a 2 s pause or a tap off the pace (outside 0.7–1.4 of it) starts a new run; waits while an outside clock leads. The header shows TAP n and the tempo | P0 | *Done; scenario tap.txt: two ENV taps 500 ms apart give 120.0, six white keys at 375 ms 160.0, K3 halves and doubles* |

### 4.5 DSP effects

ABG's four, plus the master section a live unit needs.

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-40 | **Ring modulator:** frequency (tempo-synced or free, 20 Hz–2 kHz), mix | P0 | |
| A-41 | **Stereo hi-pass filter:** cutoff, resonance; stereo spread offset between L and R | P0 | No zipper noise on knob turns |
| A-42 | **Flanger:** rate (sync/free), depth, feedback (±), mix | P0 | |
| A-43 | **Degrader:** bit depth (16→2), sample-rate reduction (44.1k→2k), drive | P0 | |
| A-44 | FX page: one FX focused at a time on K1–K4; each FX on/off by SEL+K1..K4 press; fixed order ring → HPF → flanger → degrader | P0 | Total DSP < 60 % of the render budget, all FX on |
| A-45 | **Master FX chain (replaces A-44's fixed order, 1 Nov 2026):** four slots in series, each any effect of the library (FILTER LP/BP/HP, CRUNCH = A-43, DRIVE, PUNCH compressor, FLANGER = A-42, RING MOD = A-40, TREMOLO on the tempo; A-41's stereo hi-pass is FILTER in HP), three settings, mix, bypass; ALGORITHM picks the slot, PRESETS the effect, SEL + ALGORITHM moves it; per-slot state (two of one effect never share). HOME K4 was FX, the chain's dry/wet (on the MIXER since B-33) (CRUNCH moved into the chain). Settings CHP5 | P0 | *Done; engine tests: every effect alone bounded and audible, the order matters, FX 0 all dry* |
| A-47 | **DELAY** in the chain: a stereo ping-pong at 22.05 kHz on the DUB line (0.74 s per side), time on the tempo (1/16 … 1/2, 1/8T, 1/4T), feedback, tone (each repeat darker), K4 SEND (echoes return at full). One delay: also where the DUB pad and the slices' ECHO throw; the DUB pad's K1–K4 edit it when it is in the chain; without it the delay sits after the chain with the pad's settings | P1 | *Done 1 Nov 2026; engine tests: the first echo left at 3/16, the second right* |
| A-48 | **EQ** (3 bands: a low shelf at 120 Hz, a mid bell 200 Hz – 5 kHz on K4, a high shelf at 8 kHz, ±12 dB; Simper's SVF bands) and **TAPE** (drive 0–24 dB into an asymmetric soft curve, peak-matched make-up; warmth: a head bump and the top rolled off; wow and flutter on the slot's short line) in the chain | P1 | *Done 1 Nov 2026; engine tests: EQ flat, +12 dB low ×4, −12 dB high ÷4, mid ×4; TAPE harmonics on a pure tone, wow wanders the pitch* |
| A-46 | **REVERB** in the chain: a Dattorro plate (pre-delay, four input diffusers, a modulated two-half tank, fourteen output taps), at 22.05 kHz inside on 16-bit lines (~35 KB RAM; the flangers' lines shortened to 256 to pay for it); SIZE (decay), TONE (damping), PRE (0–60 ms), MIX its level over the dry; one in the chain. STOP now fades the break out (it looped on before) so tails ring alone | P1 | *Done 1 Nov 2026; engine tests: an impulse rings and dies, left and right decorrelated, a bigger size rings longer, a second REVERB passes; RAM 79 KB of 96* |
| A-49 | **MB COMP** (a 3-band compressor: splits at 200 Hz and 2.5 kHz that sum back exactly; per band an amount = threshold 0 … −30 dB and ratio 1 … 8:1 together, made up by half the reduction at full scale; attack/release per band, low slow, high fast; MIX parallel) and **CLIP** (drive 0 … +24 dB, knee soft … hard, ceiling 0 … −12 dB) in the chain. The FX page shows MB COMP's reduction per band under K1–K3 | P1 | *Done 1 Nov 2026; engine tests: the bands sum back at 0, LOW pressed: +14 dB in gives under +3.5 dB out and 1 kHz stays, CLIP clean below its edge and held at its ceiling* |
| A-49a | **MB COMP's detail** (4 Nov 2026): an MB COMP focused has six parts, FX again stepping them before the next slot (ALGORITHM still picks the slot, opening on AMOUNT): AMOUNT (each band's amount, a macro from untouched to the band's own threshold and ratio, and MIX: as A-49), LOW / MID / HIGH (THRESH −48 … 0 dB, RATIO 1:1 … 20:1 and LIMIT in 15 steps, ATTACK 0.1 – 100 ms, RELEASE 10 – 1000 ms), GAIN (each band −12 … +12 dB after its make-up, SOLO: one band alone, no dry) and X-OVER (the low split 40 – 800 Hz, the high 1 – 12 kHz, KNEE hard … 12 dB soft, OUTPUT ±12 dB). The defaults are A-49's (−30 dB, 8:1, 10/150, 5/100, 2/60 ms, 200 Hz / 2.5 kHz, hard). Its own view replaces the chain's tiles: the parts as tabs; the spectrum 20 Hz – 20 kHz in the bands' colours, filled under the response right now (each band at its reduction and gain, the make-up left out so a pressed band dips; dotted where it rests), the splits marked; per band its in/out curve with its level as a dot riding it, its level in with the threshold, its reduction with a peak held 1 s, the ratio, threshold and gain as they act; ~30 frames a second. `brk_mbc_t` per slot (`brk_fx_set_mbc`, `brk_fx_mb_meter`), appended to the settings (320 B, moves with its slot) | P1 | *Done; engine test test_mb_detail (1:1 leaves the band, LIMIT presses harder than 8:1, GAIN +12 dB ×4, OUTPUT −12 dB ÷4, SOLO LOW / HIGH, the low split moved takes 500 Hz, ATTACK and RELEASE, the knee under the threshold); scenario mbcomp.txt; +5.7 KB flash (576.9 KB), +0.8 KB RAM* |
| A-49b | **Every effect's view, MORE and MOD** (4 Nov 2026): each effect but MB COMP has three parts on FX again (then the next slot; ALGORITHM picks the slot): MAIN (as A-45), MORE (`brk_fxx_t` x[0..3]: FILTER drive, 12/24 dB, stereo spread; CRUNCH tone, dither; DRIVE shape SOFT/TUBE/HARD/FOLD, bias, low cut; PUNCH ratio 1.5–20:1, make-up, side-chain HPF; FLANGER start delay, spread, tempo sync; RING MOD wave, RING/AM; TREMOLO shape, smooth; REVERB width, low cut, mod, diffusion; DELAY width, loop low cut, duck; EQ low and high shelf frequencies, mid Q, level; TAPE flutter, wow rate, hiss; CLIP bias, output), every default the effect as it was; MOD (x[4..7]: rate on the tempo 4 bars … 1/16 and triplets, bipolar depth, shape SINE/TRI/SAW/RAMP/SQUARE/S&H/ENV (the slot's own input followed), target K1/K2/K3/MIX; applied once a block to the render's copy of the slot). The extras carry the effect they are for: another effect's are not used (its defaults are), so old saves and moved slots stay right. Its view replaces the slot tiles: the parts; a picture computed from the settings as modulated now (FILTER and FLANGER responses, EQ ±12 dB, a tone through DRIVE / CLIP / TAPE / CRUNCH / PUNCH / RING / TREMOLO, REVERB's decay in dB, DELAY's echoes); the chain as chips; the modulator's cycle with its dot and target; the slot's level in and out (`brk_fx_meter`). Appended to the settings (`fxx`, 36 B a slot, moves with its slot). Flash: the engine's block-rate code is `BRK_COLD` (minsize) to pay for it | P1 | *Done; engine test test_fx_extras (every effect × every extra at both ends × every modulator bounded; FILTER 24 dB, SPREAD; EQ LOW F, LEVEL; CLIP OUTPUT; REVERB and DELAY WIDTH 0; PUNCH RATIO; MOD sweeping a cutoff; ENV); scenario fxviews.txt; image 581,036 B of 581,564* |
| A-45 | **Master bus:** DJ filter (one knob LP↔HP), compressor with drive, brickwall limiter | P1 | No output clipping at max settings |
| A-46 | Send FX: tape/dub delay (tempo-synced, feedback, filter in loop) and small reverb | P1 | |

### 4.6 Recording and export

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-50 | Record the performance: the FM-1 is a **USB audio input**, so any DAW or recorder captures the master output | P0 | Works class-compliant on macOS, Windows, iOS |
| A-51 | Recording starts in sync with the loop: a USB MIDI Start goes out on PLAY (DAWs can arm on Start) | P1 | |
| A-52 | **Resample:** bounce 1–2 bars of the master output into a new break slot (flash) | P2 | Bounce encodes to ADPCM in < 3 s |

### 4.7 Custom loops

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-60 | **One custom break** (14 Nov 2026, v1.4; dropped 3 Nov as "8 custom loops", back as one): a 2-bar break of the player's, a bank of one slot (§8.3) in the data area at 0x97000 (14 sectors, 56 KB), written over USB by the site's break manager (`breaks/`, app/site/breaks.html: load a sample, two bars of it, levelled, at most 22.05 kHz (lower for breaks under 99.4 BPM, to fit the PCM buffer), sixteen slices on the hits, IMA ADPCM, exactly as tools/prep_breaks.py; a chopped preview of the ADPCM decoded again; send; read the break on the FM-1 back and play it; delete). SysEx F0 7D 43 48: INFO, BEGIN (erase), DATA (512 B, acknowledged), COMMIT (the header last, CRC-32 checked), READ, DELETE; writes only while stopped. Present, it is break 1 and the break at power-on; the built-in breaks follow | P1 | *Done; tests/custom_break.sh (upload, refused while playing, break 1, played, kept at power-on, read back byte for byte, deleted), tests/page_parity.sh (the page = prep_breaks.py byte for byte). +1.6 KB of flash* |
| A-61 | **Prep tool** (`tools/prep_breaks.py`, Python stdlib only): WAV in → trim to whole bars (by BPM or detected) → loudness to −16 dBFS RMS of the loud parts with a look-ahead peak limiter (3 Nov 2026; was peak-normalised, THINK sat ~8 dB under DRUMMER) → slice markers (grid or transient) → resample → IMA ADPCM → bank image + manifest | P0 | Amen 2 bars fits in < 45 KB; the 8 breaks within 0.6 dB of each other at the output (simulator) |
| A-62 | **Upload** over USB: CLI (`tools/fm1_breaks.py upload`) and a web page (Chrome/Edge, Web MIDI SysEx) | P0 | A full bank uploads in < 60 s; a failed upload leaves the old bank intact (A/B or verify-then-commit) |
| A-63 | On-device slice editor (EDIT): move markers, nudge in 1 ms, set slice count, set native BPM, rename | P1 | |
| A-64 | Bank capacity shown before upload ("what fits"), including `--dry-run` without the FM-1 | P0 | |

### 4.8 MIDI control

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-70 | Transport: Start/Stop/Continue in; **MIDI clock in** (USB and TRS) with tempo follow; clock out over USB | P0 | Locks to CDJ/DAW clock in < 2 beats; follows tempo changes. *Done 30 Oct 2026 on the GLOBAL page: clock in follows the tempo (a beat of ticks, smoothed), START/STOP/CONTINUE (continue: from the song position since v1.3, A-78), phase eased every beat (`brk_sync`, jumps when > 1.5 steps off); clock out 24 ppqn sample-marked by the engine, sent on the 1 kHz tick, START/STOP with PLAY; MIDI TO picks USB / Bluetooth / both. Engine tests: 96 ticks a bar with and without swing, easing onto a clock 0.4 step off, jumping. Host scenario midi.txt* |
| A-71 | **Bluetooth MIDI** (fm1-base's own stack): on/off on the GLOBAL page, at power-on as saved, advertised as "CHOPPAH XXXX"; clock in and out over it | P1 | *Done 30 Oct 2026 (~40 KB of flash)* |
| A-72 | **Bluetooth audio out** (fm1-base's A2DP source, SBC, `bt_audio = true`): GLOBAL's third part: K1 on / off (at power-on as saved, the last device connected again), K2 the device (remembered, then found), K3 a 10 s scan, K4 connect / hang up (SEL + left: forget). The FM-1's own output mutes while it streams; stereo; 150–300 ms late (listening, not playing). Paid for with the 31-pixel font (20 KB of flash: the title is FONT_B doubled, the platform's big face FONT_B), the bank build's synthesised-break code, the canvas cut to 240 × 60 (the pad and key views drawn in two bands: 17 KB of pool for the packet queue) and the DUB line to 0.70 s | P2 | *Built 2 Nov 2026; host scenario btaudio.txt with a pretend radio (the host has none); not yet heard from an FM-1* |
| A-75 | **Notes play slices and drums** (3 Nov 2026): notes 48–63 (C3–D#4) on any channel play slices 1–16, held like the white keys (snap, key loops); 36 the kick, 38 the snare, 42 / 44 / 46 the hat, also while stopped; with REC on and playing they record into the pattern (B-22) | P0 | *Done; scenario seq.txt: a note recorded, a slice played by note* |
| A-76 | **Notes press the black keys** (13 Nov 2026): notes 64–74 (E4–D5) on any channel press black keys 1–11, held for the note, as if pressed on the panel (read with the keys in `input()`, so every page does its own: HOME the performance pads, ARP the effect pads, SEL + the note holds an ARP pad); a note shorter than a frame still presses the key for one | P1 | *Done; scenario midipads.txt* |
| A-72 | Break select by notes (separate octave) and Program Change; pattern select by Program Change | P1 | *Done 13 Nov 2026 (v1.3): notes 24–35 (C1–B1) breaks 1–12, program change 0–15 the pattern (at the loop's end while playing), 16–31 the break (at the next bar); scenario midimap.txt* |
| A-73 | CC map for K1–K4 and all FX parameters; CC out on knob turns | P1 | *Done 13 Nov 2026 (v1.3): CC 20–23 turn K1–K4 on the page shown (by as much as the value moves; the first value only places the fader), CC 24–39 the chain's four slots' SET 1–3 and MIX (0–127 over the range, applied at the next frame). Out (CC OUT): K1–K4 as CC 20–23, a value moved by the turns; a chain slot's knob on FX as its own CC instead. The pads' and the MORE / MOD parts' settings have no CC. Map in the manual (§7, MIDI map); scenario midimap.txt* |
| A-74 | MIDI channel selectable (GLO) | P0 | *Done 13 Nov 2026 (v1.3): GLOBAL's fourth part, CHANNEL: K1 OMNI (the default: in on any, out on 1) or 1–16 (in and out on it); notes, CC and program changes follow it, the clock and transport have none. Settings `midi_ch`, `midi_out` appended (older saves: OMNI, nothing out)* |
| A-77 | **MIDI out besides the clock** (13 Nov 2026, v1.3): CHANNEL's K2 NOTES OUT (the panel's keys: white 48–63 where they play slices, black 64–74, velocity 100), K3 CC OUT (A-73), K4 PC OUT (pattern changes 0–15, break changes 16–31), each off by default; out where MIDI TO says. Nothing that came in is sent back out (`mo_quiet`), so a DAW can record and play back, and a thru loop doesn't feed itself | P1 | *Done; scenario midimap.txt* |
| A-78 | **Song position** (13 Nov 2026, v1.3): with CLOCK IN, SONG POSITION (F2) sets where CONTINUE starts (16ths from the song's top, the loop's step = that mod its length; the next two 16ths place the loop at once, then every beat as before); START from the top. Out: START with PLAY (CHOPPAH always plays from the top, so no position is sent) | P1 | *Done; scenario midimap.txt: a continue at 16th 16 plays steps 16–20* |
| A-79 | **SYNC OFFSET and launching** (BREAK KAP FM-1, 22 Dec 2026): following a clock, SELECT offsets the loop -300..+100 ms (`set.sync_ofs`, `brk_sync_to`: the first beats after a start placed at once); a program change 0-15 launches a pattern on the bar from its first step (`pc_launch`, `brk_other_bar`), the chain off; 32-46 the songs | P1 | *Done; engine tests, scenario launch.txt* |
| A-79 | **STATUS** (29 Nov 2026, BREAK KAP FM-1): SysEx F0 7D 43 48 07 F7 asked, the reply 0x47 (38 bytes packed: playing, tempo, page, break and its name, pattern, step and its place in the bar, slice, key, pads, tape, gate, roll, the drum lanes; `status_send` in ui/main.c), for BREAK KAP PADS's screen (a tablet or a phone polling it about 20 times a second). Over Bluetooth too: the ask comes as USB-MIDI SysEx packets through `plat_midi_in` (fm1-base passes them on), the reply goes back to the link that asked as packets (`app_loop`, `status_send(to)`). COLD SWEAT left the built-in bank to make room (the custom break can still take it) | P1 | *Done; untested on the FM-1* |
| A-80 | **The lo-fi LCD** (29 Nov 2026, BREAK KAP FM-1): the whole screen in one amber, as a dot LCD. The faces are pixel faces (`app/tools/pixfont.py`, an app generator: Terminus, the values and readouts in 2 x 2 pixels); the neutral steps warm (`app_ui_init`), the accent the palest amber (`C_WHITE`, common.c); a black canvas gets the panel's unlit dots every 3 pixels (`lcd_cv_begin`); the waveform and the slice shapes in 2 x 2 dots. **ZOOM**: a pad held takes the whole screen in cream amber, its name in big pixels, its picture (16 x 16 pixels of 6, moving as the effect does: `z_pix` in ui/pads.c), the knob turned last (K1-K4) with its value and bar, the four knobs under it; let go, the page comes back. A white key held (160 ms, or a knob turned) has its own ZOOM too (keys.c `draw_kzoom`): SLICE n and its length (FX flipped: its effect), its loop window in big pixels as tall as its loudest, the part played this repeat dark, the playhead a bar, K1-K4's value and bar. | P1 | *Done; untested on the FM-1* |
| A-81 | **LOAF BREAKER's breaks and kicks** (29 Nov 2026, BREAK KAP FM-1): the built-in bank is LOAF BREAKER's seven (FLEXOR's, its 0.9.95: AMEN10 135 at power-on, AMEN20 164, UPDOWN 165, AMEN19 172, FOCUZ 175, DETEST 175, AMEN14 175; FOCUZ and DETEST in breaks/flexor/, from his repo), the classics out (220.9 KB). The kick engine is LOAF BREAKER's (app/dsp/kick.c, kick.h, brk_math.h from FLEXOR-R/loaf-breaker, MPL-2.0, as CHOPPAH's): the same kick_t, so a saved kick still loads; its eleven built-in kicks on the KICK page's PRESET (909, 909 DRIVE, TECHNO, EARLY HC, ROTTERDAM, INDUSTRIAL, TERROR, SPINE, GABBER, MILLENNIUM, DOOMCORE, KICK_PRESET_ORD's order). Its KICK LAB, SYNTH, STACK and the rumble line are not wired (their parts of TERROR's sound that LOAF BREAKER's app adds are not here) | P1 | *Done; untested on the FM-1* |
| A-82 | **REC records the black keys, in layers** (29 Nov 2026, BREAK KAP FM-1): with REC on and playing, the black keys held (on the panel or by MIDI notes 64-74) are added to each step they are held over, layer on layer: REC stays on, the pattern plays what it holds while the next is added. A step keeps a mask of the 11 pads (pat_t st[k][3] bits 0-7, st[k][2] bits 3-5 bits 8-10, bit 7 set: the mask; clear, st[k][3] is one pad + 1, as the first REC of that day wrote: `step_pads`); the engine holds them on those steps with the ones held by hand (brk_step_t.pads, brk.c `pat_pads`, block by block), so the FX chain's FILTER and DUB follow. A black key pressed with SEL held while REC is on erases its pad from the steps it is held over (it doesn't sound; ERASE on the header). SEL + REC clears them all with the pattern. While REC is on, ZOOM is red instead of amber, and the waveform's played part too. Probe pat_pads; scenario recpads | P1 | *Done; untested on the FM-1* |
| A-83 | **LOAF BREAKER's kick settings, clap and open hat** (29 Nov 2026, BREAK KAP FM-1). The break buffer for 2 bars at 129 BPM and up (CH_PCM_MAX 81,920: LOAF BREAKER's breaks start at 135; 48 KB of the pool freed; a slower custom break: the page and prep_breaks.py at a lower rate). The KICK page (EDIT) opens on KICK: LOAF BREAKER's twenty kicks, KICK 1-20 (each its own sound, SYNTH and LAB, its changes kept as another is picked; they begin as the eleven built-ins in order, then nine of them made over, each its name: TERROR WRAP, GABBER FUZZ, 909 TUBE, DEEP TECHNO, SCREAM HC, ROTTER SPLIT, DOOM CRUSH, MILLEN SINE, INDUS CHOP (app.c KVAR; a BKM1 save's KICK 12-20 become these); KICK 1 an older save's kick), the one playing big; K1 picks one, and the pattern playing keeps it (settings_t.pat_kick: another pattern brings its own kick in); PRESETS puts a built-in kick's sound on it; K2 DISTO, K3 DRIVE, K4 VOLUME (the MIXER's, every kick's). SAVE keeps them (OBJ_KMEM at 0xD8000, 3124 B, in the pool; scenario kmem). After MACRO: DISTO (TERROR: AMOUNT, TYPE of nine, DRIVE, SCREECH), DISTO + (SUB, FIZZ, SUSTAIN, TAIL), SCREAM (TERROR 2: AMOUNT, SUB, SCREAM, PUSH), all in kick_t's spare bytes; SYNTH (DROP, TIME, SHAPE, HOLD), SYNTH + (RUMBLE, LENGTH, ASYM, TUNE), LAB (TAIL mode, NOTE, END, DRIVE), LAB + (CURVE, FILTER, F TIME, AMOUNT): settings_t's ksyn and klab, appended; the RUMBLE's line in the pool (8 KB). PRESET brings each built-in kick's own SYNTH and LAB (LOAF BREAKER's KT_X, app.c kick_extra; its KICK EQ not here). The drums are LOAF BREAKER's engine (app/dsp/perc.c, perc.h, adpcm.c): the 909 kit to start; a CLAP (EDIT's fourth drum, its own presets, settings_t.clap appended; SEQ's CLAP lane in pat_t's spare word; MIDI note 39); the hat open on a step (SEQ's HAT lane: a key turns a step off, closed, open, off; st[n][2] bit 6; it plays as the hat with a longer decay, the engine's PV_STAB). Scenarios kicklab, clap | P1 | *Done; untested on the FM-1* |
| A-84 | **Roobert** (29 Nov 2026, BREAK KAP FM-1): the titles and the big values (B, M, L: the break's name, TAPE STOP, KICK 7 TERROR, the tempo) in Roobert, Panic's, from the Playdate SDK (CC BY 4.0, not modified: app/fonts/roobert, its .fnt files and glyph tables; app/tools/fnt2bdf.py turns them into BDFs at the build for pixfont.py); the small faces (T, XS, S) Terminus's pixels. Credit: README, app/fonts/roobert/NOTICE.md. CHOPPAH_FACES=terminus builds the Terminus faces alone | P1 | *Done; untested on the FM-1* |
| A-85 | **CLOUD** (29 Nov 2026, BREAK KAP FM-1): a white key's fifth MODE: held, a grain cloud of its window (app/dsp/grain.c, platform-free, for the plugin and a device of its own later: up to 12 grains, a smooth window each, from the break's PCM, no buffer). LENGTH its zone, START its spot, PITCH its pitch; FX held: SIZE 10-500 ms, SCATTER, DRIFT, TEXTURE (thicker to 50 %, then detuned and some backwards), shared by all CLOUD keys (settings `cloud`, appended). Playing it takes over while held, like a key's loop; the ZOOM lights the grains. Tests: test_cloud (engine), scenarios/cloud.txt | P1 | *Done; untested on the FM-1 (CPU)* |
| A-86 | **REC as played** (30 Nov 2026, BREAK KAP FM-1): REC writes a black key (or, on ARP, an effect; since 25 Dec 2026 the render itself switches those on and off, by the block, like the pads) held as it was played, when it was pressed and for how long, in 16ths of a step (not rounded to steps): each pattern up to 46 pieces (brk_padev's intervals: start, length, pad; the same pad's pieces join, SEL + the key erases that much); OBJ_PEV (0xD6000, in the pool, SAVE keeps it), SEL + REC clears them, SEL + SAVE takes them back with the pattern. The pads an older firmware wrote by steps still play (and erase) | P1 | *Done; untested on the FM-1* |
| A-87 | **PULL** (30 Nov 2026, BREAK KAP FM-1): SysEx cmd 8 asks, any time, for what the FM-1 has made, piece by piece (≤ 256 bytes a reply 0x48): 0 INFO (the break and its name, the pattern, tempo, swing, the kick playing, each pattern's kick, the sizes), 1 the 16 patterns, 2 the pads as REC played them, 3 KICK 1-20. BREAK KAP the plugin's ⇩ FROM FM-1 takes them over USB MIDI. Test: scenarios/pull.txt | P1 | *Done; untested on the FM-1* |
| A-88 | **REC writes the key** (30 Nov 2026, BREAK KAP FM-1): a white key REC records is written as the key: its step (byte 1: 0x40) plays the slice as that key, with its settings as they are (PITCH, LENGTH, START, MODE, CLOUD; its slice effect), as if pressed there; the steps it was held over (0x60) hold it on; let go, the next step plays. SEQ shows KEY / KEY HELD (PITCH turned: a pitch again). STEP_KEY / STEP_KEYHOLD in the engine; a hand's key takes over. Tests: test_keystep, scenarios/reckey.txt | P1 | *Done; untested on the FM-1* |

### 4.9 Help and interface

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| A-80 | Hold-for-help cards on every button | P1 | |
| A-81 | Manual (docs/MANUAL.md → site) | P1 | |
| A-82 | Screen-reader words (fm1-reader) | P2 | *Done 14 Nov 2026 (v1.3.2, discussion #2): app_say to the reader (settled runs, warnings kept whole), speak() for pages, parts, held keys and pads, the SEL card, WHERE, play / stop; app/words.tsv (the words files in app/web/words/, on the site); tools/sr_audit.sh: fm1-reader's audit over a walk of every page and value (tools/sr_walk.py) and the scenarios, no errors or warnings; scenario reader.txt. ~1.3 KB of flash; its text shares the demo's stars in the pool (48 stars, were 64)* |
| A-83 | **Battery in the header** (7 Nov 2026): the level next to the header's level meter (fm1-base's `plat_battery`: 0..3 bars, 4 a USB host powers the FM-1, -1 not read yet): a small battery outline with its bars from the foot, red at one bar or none (a bolt while USB powers it), nothing before the first reading. It redraws when the level changes, not every frame | P1 | *Done; host scenario: the icon beside the meter at 3 bars; 0 and 1 red, 4 the bolt. Not yet seen on an FM-1* |

---

## 5. Feature set B: Performance mode

Performance mode is the default **HOME** screen with the keys set for playing live. The aim: two hands
on the keys, eyes on the crowd.

### 5.1 Black-key FX pads (momentary, combinable)

| Key | Pad | What it does while held | Pri |
| --- | --- | --- | --- |
| B1 | **ROLL 1/8** | Beat-repeat the current position at 1/8 | P0 |
| B2 | **ROLL 1/16** | ... at 1/16 | P0 |
| B3 | **ROLL 1/32** | ... at 1/32 (with B1/B2: 1/8T, 1/16T) | P0 |
| B4 | **REVERSE** | Reverse gate (A-35) | P0 |
| B5 | **FREEZE** | A-30 | P0 |
| B6 | **HALF** | Half-speed (one octave down, tape style) | P0 |
| B7 | **TAPE STOP** | Pitch-and-speed ramp down over 1/4–2 beats; release spins back up | P0 |
| B8 | **STUTTER GATE** | Trance gate at 1/16 with swing | P1 |
| B9 | **RANDOM** | Step randomisation (A-31) | P0 |
| B10 | **FILTER THROW** | Sweeps the DJ filter to LP (SEL: HP) and back on release | P1 |
| B11 | **DUB THROW** | Sends the current step into the dub delay at 100 % | P1 |

- Pads combine (ROLL + REVERSE = reversed roll).
- **While a pad is held, the screen shows its animation and K1–K4 tune it** (built 30 Oct 2026): rolls rate /
  decay / pitch ramp, reverse speed, freeze length / pitch, half speed, tape stop and spin-up times, gate rate /
  length, random amount / pitch, filter target / resonance / speed, dub time / feedback / tone / mix. Kept by SAVE.
- B11 DUB THROW is a tempo-synced dub delay (64 KB line in the pool) whose echoes ring on after the pad.
- Pad assignments are configurable in GLO (P2).
- **SEL + black key** latches a pad until pressed again (P1).

### 5.2 Live chopping

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| B-10 | **Hold a slice key = loop it** at the step grid until released; release rejoins in phase | P0 | |
| B-10a | **Key loops (done 30 Oct 2026):** each white key has its own loop, tuned with K1–K4 while held: LENGTH 1/8–16 slices (plus 1.5 and 3 slices since 14 Nov 2026, v1.3.1: 3/16 and 3/8 on the 2-bar breaks, the jungle chops; a user's request; stored after the old ones so saves keep their lengths), PITCH ±12, START 0–15/16 of the slice, MODE loop / ping-pong / reverse / one shot; SEL resets. Held ≥160 ms (or a knob turned) the strip shows the key's window zoomed, the played part lit, the playhead, repeat dots; a dot marks keys with settings. Works stopped too. Saved with SAVE | P0 | The loop restarts on the tempo grid (engine test); one shot turned back to loop loops again |
| B-11 | **Two slice keys held = ping-pong** between them each step | P1 | |
| B-12 | **Scratch scrub:** turning SELECT on HOME scrubs the playhead (vinyl-style), with momentum; release returns to the loop | P1 | Scrub audio is continuous (no gaps) |
| B-13 | **Choke / mute group:** slices cut each other (mono) or overlap (poly, 4 voices) | P0 | Default mono, like a classic sampler |
| B-14 | **Swing** 50–75 % on the 1/16 grid | P0 | |
| B-15 | **Double-time / half-time** of the sequencer (not the pitch) | P1 | |
| B-16 | **Slice pitch on the fly:** hold a slice key and turn K1 to repitch that slice ±12 | P1 | |

### 5.3 Step sequencer with locks

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| B-20 | **16 patterns** (3 Nov 2026), each the break's steps (32: the breaks are 2 bars; not changed to 1.5 bars) and three drum lanes of 16 steps (kick, snare, hat) repeating every bar. PRESETS picks one on most pages; while playing the change waits for the loop's end (the header shows "P2>"). Saved in OBJ_PAT (0xDA000, 1.6 KB) with SAVE | P0 | *Done; scenario seq.txt* |
| B-21 | Per step: slice (LOOP = follow the break, where the generator works, a slice of its own, or OFF), pitch (±12), ratchet (HITS 1–4), reverse. SEQ page: ALGORITHM picks the lane (STEPS 1-16, STEPS 17-32, KICK, SNARE, HAT); on a break lane the white keys pick the step and K1–K4 set it, on a drum lane they toggle its steps. Gate length, probability and FX locks per step not built | P0 | *Done (partly: no per-step gate, probability or FX lock)* |
| B-22 | **Record live:** REC (any page) while playing writes each white key into the pattern at the step it lands on (the step playing, or the next past its middle), MIDI notes too (A-75); SEL + REC clears the lane on SEQ; elsewhere the slices and pads REC wrote, the drum lanes kept (BREAK KAP FM-1, 30 Nov 2026) | P0 | *Done; scenario seq.txt* |
| B-23 | Pattern change at the loop's end (built, B-20); chain patterns (song mode, up to 32 entries) | P1 | *Done 21 Dec 2026 (BREAK KAP FM-1): each song's CHAIN, HOME's third page (32 places; a white key shows, again plays from there, the empty one adds the pattern playing, SEL + it takes out; K1 place, K2 pattern, K3 loops, K4 on; REC + black keys 1-11 add; SEL + REC clears), `set.chain` appended; scenario chain.txt* |
| B-24 | Copy/paste step, page, pattern (SEL+SAVE / SEL+key) | P1 | |
| B-25 | Knob motion recording (one lane per FX param, P-lock style) | P2 | |
| B-30 | **Gate** (PERFORM K3, K1 since B-33, global): every slice the loop plays sounds for 5–100 % of its own length, then a 3 ms fade; follows tempo and pitch; for the loop, ratchets and RANDOM (key loops and rolls have their own lengths; FREEZE ungates). Replaced the PERFORM page's copy of CMPLX (still on GENERATOR). *Done 31 Oct 2026; engine test: at 25 % the second half of each slice is silent* | P1 | |
| B-31 | **Snap** (GLOBAL, second half, K3): where a white key pressed while playing lands: OFF (at once) or the next point of a grid 1/8, 1/4, 1/2 (default: the old next-16th on 2-bar breaks), 1, 2 or 4 slices apart from the pattern's start; whole steps follow the swing (on_step), less than a step is counted in samples. *Done 1 Nov 2026; engine tests: 2 slices waits a step more, OFF at once, 1/4 slice a quarter step on* | P1 | |
| B-33 | **MIXER on LFO** (2 Nov 2026; 3 Nov: the soundboard's OVERLAY gave way to PERC): LEVELS: K1 BREAK (the break and its throws, eased), K2 KICK (= kick VOLUME), K3 PERC (the snare and the hat), K4 FX (the chain's dry/wet), as faders with the break's, the kick's and the drums' meters and the chain's slots; LFO again, GROOVE: K1 swing, K2 DRUMS, the drums' route. Swing and FX moved off PERFORM, which keeps GATE (K1) and the DJ filter (K2). BREAK level appended to the settings | P1 | *Done; scenario mixer.txt: the break down leaves the kick alone, both down is silence* |
| B-34 | **The DJ filter is the break's** (2 Nov 2026): it moved from the end of the output stage to the break's input of the chain (the break and its echo / reverb throws); the drums through the chain join after it, the drums around the chain later still, so a sweep leaves them full. The FLT pad throws it the same way | P1 | *Done; engine test: low-passed, a 4 kHz break is gone while the kick passes* |
| B-32 | **Slice effects:** each slice its own effect while it plays (loop, key, roll): LO-PASS, HI-PASS, CRUNCH, DRIVE, RING MOD, ECHO / VERB throws into the chain's delay and reverb, plus its LEVEL. A key held + FX flips K1–K4 to it (EFFECT, AMOUNT, TONE, LEVEL); blocks show a tag. Run per voice (a slice's state starts with its hit), the throws on two send buses out of the engine. Settings CHP6 | P1 | *Done 1 Nov 2026; engine tests: level 0 silences that slice alone, LO-PASS darkens it, ECHO throws it alone* |

### 5.3a Control rules (3 Nov 2026, from the control map's review)

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| B-40 | **Encoder roles:** ALGORITHM picks what the page edits (FX slot, kick layer, SEQ lane, drum voice, GLOBAL's part), the break on HOME / ARP / MIXER; PRESETS what goes in (effect, kick, drum sound), the pattern elsewhere. SEL + ALGORITHM = the break and SEL + PRESETS = the pattern on every page | P1 | *Done; scenario controls.txt* |
| B-41 | **A page button again = its next part**: GLO 3 parts, EDIT 5, LFO 2, ENV 2, FX its 4 slots (on letting go, so FX held + ALGORITHM can move the slot), SEQ its 5 lanes; a dot per part between the pads and the knobs. FX's bypass moved to SEL + FX | P1 | *Done; scenarios fxchain.txt, controls.txt* |
| B-42 | **Undo:** one copy of the pattern before SEL + ARP, SEL + REC and a drum lane's FILL / CLR / COPY (a burst of one change is one); SEL + SAVE swaps it back (again: redo); ~140 B of RAM | P1 | *Done; scenario controls.txt* |
| B-43 | ~~**The page's help line** under the waveform: KEYS / ALGO / PRESETS~~ Removed 3 Nov 2026 (the user's call: the tabs say enough; the waveform has its rows back, 44) | P2 | *Removed* |
| B-44 | **The drums' route has one home**, MIXER GROOVE K2: SEL + EDIT and KICK OUT's ROUTE removed | P2 | *Done* |
| B-45 | **HOME K3 FX, K4 COMPLEXITY** (mirrors of MIXER K4 and the GENERATOR's K1) | P2 | *Done* |
| B-46 | **SEQ drum lanes' knobs:** K1 FILL (n hits spread evenly from the downbeat, Euclidean), K2 ROTATE, K3 clear (left) / four on the floor (right), K4 copy the previous pattern's lane | P2 | *Done; scenario controls.txt* |
| B-47 | **SEL pressed alone** (held a second until 3 Nov 2026, when tap tempo left SEL): the strip lists the SEL combinations (FX page: SEL + FX, FX + ALGO); SEL again, or any other button, key or knob, closes it | P2 | *Done; scenario controls.txt* |
| B-50 | **EDIT's drums show their waveforms** (3 Nov 2026): the lower strip's three boxes each draw one hit of the drum (`kick_shape`, `perc_shape`: offline, worked out again when its settings change), over a window fitting its decay, as tall as the box | P2 | *Done; engine test: perc_shape a hit, then its tail* |
| B-51 | ~~**Fills on ARP**~~ (3 Nov 2026, v0.52): eight fills on the white keys (ROLL, SNARE / KICK rushes, RANDOM, REVERSE, STOP, DROP, HALF), an auto fill. **Dropped** for B-52 the same day: the engine's fills removed, their 8 settings bytes kept as reserved | — | *Replaced by B-52* |
| B-52 | ~~**Overlay effects on ARP**~~ (3 Nov 2026; **removed 8 Nov 2026** for B-55, the user's call: "bad"; its 20 settings bytes kept as reserved): sixteen effects over the whole mix (after the FX chain), one a white key, on while held, any together, each fading in and out over 5 ms: DIVE (low-pass sweeping down), RISE (high-pass sweeping up), RADIO (band-pass), WAH (resonant band on the beat), CRUSH (bits), LO-FI (sample rate), DIST, RING (ring mod), CHOP / GATE (level cut on the rate, twice it), DUCK (pump each beat), PAN (auto-pan), BOOM (bass), WOBBLE (tape wow / flutter), JET (flanger), CUT (silence). Each its own AMOUNT (K1: the one touched last); K2 RATE 1/4–1/32, K3 SWEEP 1/4 bar–2 bars, K4 LATCH (press on / press off, latched ones stay on other pages). `dsp/ovl.c` (platform-free), a 4 KB delay line in the pool, settings appended after the reserved bytes | — | *Replaced by B-55* |
| B-53 | **The start screen lights the buttons** (3 Nov 2026): a comet runs through the 14 buttons as the break drops in (OCT− and OCT+, the top row left to right, the bottom row back; one lit, two mid behind, the rest it passed glowing), all flash as the mark completes, then PLAY blinks green with PRESS PLAY; normal lights once the slicer opens | P2 | *Done* |
| B-54 | **Demo mode** (3 Nov 2026): untouched for a minute while stopped (three while playing), five full-screen scenes of 8 s at 25 fps, on the tempo (the break's beat while it plays): BARS (the mark bouncing to an Amen beat), WAVE (the waveform scrolling, a slice chopped each beat), TUNNEL, WORMHOLE (a wireframe tube of twisting rings bending to a glowing core, a lurch each beat; added the same day), STARS; the buttons' comet round and round, the keys with each scene (the bars, the playhead, the tunnel outwards, the wormhole's swirl, twinkling). Any key, button or knob ends it and does nothing else. `ui/demo.c`, ~0.9 KB of RAM (the stars in the pool) | P2 | *Done; scenario demo.txt* |
| B-55 | **Effect pads on ARP** (8 Nov 2026, replacing B-52): the white keys play slices as on HOME; each of the 11 black keys is an effect slot of the FX library (all but MB COMP, whose detail is the chain's) over the whole mix after the chain and the DUB delay, before the limiter; on while held, **SEL + the key holds it** (again: lets go; held ones sound on every page). The key pressed last, or ALGORITHM, is shown in the FX page's view (A-49b: its picture live, its modulator, its level in and out; the key's state HOLD / ON / OFF): PRESETS its effect, K1–K3 its settings, K4 its mix, ARP again its MAIN / MORE / MOD parts. The pads under the strip name each key's effect (LP / HP / BP for the filters), lit while on, an amber line when held. The engine runs 4 voices (`BRK_PAD_V`; `brk_fx_set_pad`, state in the pool via `brk_fx_pad_buffer`, 8.6 KB, the overlays' 4 KB line gone): each fades in and out over ~5 ms; REVERB and DELAY gate their send so the tail rings on (`brk_fx_pad_busy` until quiet); a fifth key takes a free voice, else the oldest let go, else the oldest (a held one taken over lets go). One REVERB and one DELAY in all: a pad's passes when the chain has its own. The overload guard (E-7) sheds the pads first. Defaults: LP, HP, BP filters, CRUNCH, DRIVE, RING MOD, FLANGER, TREMOLO (1/16 gate), TAPE, DELAY 3/16, REVERB; **since 21 Dec 2026 (BREAK KAP FM-1) the first five are PlayLoop FM's ORBE (a resonator on a note of C minor pentatonic, F2–F4, ringing out like REVERB and DELAY), COMB (a flanger with feedback swept over 1/2–4 bars), an FM (the sound's phase swung at 20 Hz–2 kHz), its CRUSH and its FUZZ**, five new FX-library effects (also on the FX page; `settings_t.arp_pl` appended: a save from before gets them on those five keys). REC writes the keys as played beside the pads (A-86, ids 16–26). Settings: `pfx[11]`, `pfxx[11]` appended | P1 | *Done; engine test test_pad_fx (a low-pass pad held and let go, on the drums around the chain too, MB COMP passes, a REVERB tail rings on then frees its voice, every effect on four voices bounded); scenario arp.txt; image 576,068 B, pool headroom 8.3 KB* |
| B-48 | **SEQ sequences, EDIT designs** (3 Nov 2026, the user's call): the drums' steps live on SEQ's lanes only (the white keys play slices on every other page); EDIT holds the kick, the snare and the hat (EDIT again: the next drum; ALGORITHM the drum's part: the kick's 11 = MIX, each layer and its FX, MACRO, OUT; the snare's / hat's SOUND, SHAPE); the lower strip shows the three drums, lit on their hits. ENV went to tap tempo (A-38) | P1 | *Done; scenarios kick.txt, perc.txt* |
| B-49 | **A tab bar** replaces B-41's dots: right under the header on every page (since 3 Nov 2026; first under the waveform), tap tempo's too, the button's name as printed, then the page's parts as tabs (the one you are on filled amber), and on EDIT / FX the part edited, "< SUB FX >"; the help line (B-43) under it | P1 | *Done* |

### 5.4 Performance screen (HOME)

- Top bar: break name · BPM (tap to set) · bar.beat · pattern · clock source icon.
- Middle: waveform of the break with slice markers, the playing slice highlighted, playhead.
- Pad strip: 11 small boxes lit when a black-key pad is active.
- Bottom: K1–K4 labels and values: default **FILTER · PITCH · COMPLEXITY · FX MIX**.
- Key LEDs: white key of the playing slice lit; held pads lit; steps lit in SEQ.

---

## 6. Modes and pages

| Page (button) | K1 | K2 | K3 | K4 | SEL page |
| --- | --- | --- | --- | --- | --- |
| HOME (perform) | Gate | DJ filter on the break | FX | Complexity | Tempo (tap) |
| LFO (mixer, built) | Break level | Kick level | Snare and hat level | FX | LFO again: swing · drums route |
| SEQ (built) | Step slice | Step pitch | Hits (ratchet) | Reverse | ALGORITHM: the lane |
| HOME again (generator) | Complexity | Anchor | Roll | Fill | Retrig 2× · 3× · 4× · 8× |
| ARP (effect pads, built) | The shown key's setting 1 | Setting 2 | Setting 3 | Mix | Black keys: the effects (B-55); ARP again: MORE, MOD; SEL + black key: hold |
| EDIT (break) | Slice select | Start nudge | Slice count | Native BPM | Gain · Trim · Name · Mode (repitch/stretch) |
| FX | Focused FX param 1 | param 2 | param 3 | Mix | FX again: MORE, MOD (an MB COMP its six parts), then the next slot · SEL + FX on/off |
| ENV (snare / hat, built) | Level | Tune | Decay | Tone | ENV again: snap / cut · drive |
| LFO (planned; the button is the MIXER now: an LFO needs another home) | Rate (sync) | Depth | Target | Shape | Retrigger on bar |
| GLO | MIDI channel | Clock source | Clock out | Looper length | Pad map · Velocity · Brightness |

---

## 7. Sound engine requirements

| ID | Requirement | Pri |
| --- | --- | --- |
| E-1 | Playback interpolation: 4-point Hermite (P0); linear as a "crunch" option (P1) | P0 |
| E-2 | Voices: 1 mono (default) or up to 4 poly with choke groups | P0 |
| E-3 | Sample-accurate step scheduling inside the 256-frame block (no 1 ms tick jitter) | P0 |
| E-4 | Fades on every start/stop/cut (A-6) | P0 |
| E-5 | Time-stretch mode (granular, tempo without pitch change) per break | P2 |
| E-6 | Character: optional 12-bit / 26 kHz "SP-1200" output stage, separate from the Degrader | P2 |
| E-7 | Overload guard: if the render exceeds 85 %, drop poly voices first, then FX quality, never audio (`APP_OVERLOAD`). *Done 4 Nov 2026 (v0.60 glitched and reset under heavy chains: the watchdog, the render starving the loop): the platform calls `app_overload` over 90 %; the FX chain bypasses its last slot on (one more each ~0.2 s it goes on), each back after 2 s clear, the header says OVERLOAD (`brk_fx_overload`, `brk_fx_shed`); engine test test_overload. The chain's per-sample loop now runs from RAM (`fx_samples` in .ram_text, BRK_RAM: no flash-cache misses, stored LZMA-packed), the meters follow only the slot on screen (or one whose ENV needs them)* | P0 |
| E-8 | FX chain can run on the second core (`plat_cpu2_run`) with fallback to one core | P1 |
| E-9 | **Pitch mode** (GLOBAL, second half): KEEP LENGTH (the default since 1 Nov 2026) or SPEED (repitch); KEEP LENGTH is a granular pitch shift in the voices (two triangle grains of 10–80 ms reading at the pitch while the voice runs at the tempo's speed) for every semitone pitch; speed effects stay speed. *Done 31 Oct 2026; engine test: +12 on a 1 kHz tone sounds at 2 kHz with the voice at 1x* | P1 |
| E-10 | **Roll level and swell:** the rolls' K4 LEVEL (5–100 %, the repeats' start level: ghost notes) and DECAY both ways (down: each repeat quieter; up: a swell to full). *Done 31 Oct 2026; engine tests* | P1 |

---

## 8. Architecture

### 8.1 Code layout

```
app/
  app.h, app.c      platform contract (init, render, panic, store map), settings, patterns, MIDI, the render
  ui/*.c            the pages, included by app.c in order (one unity build, 3 Nov 2026): common, fx, pads,
                    keys, bta, global, seq, kick, perc, mixer, screen, main (input, LEDs, the frame)
  dsp/
    brk_bank.[ch]   sample bank format: header, slots, slice tables, IMA ADPCM data in flash
    adpcm.[ch]      IMA ADPCM decoder (into pool RAM)
    brk_voice.[ch]  slice voices: Hermite resampler, fades, reverse, pitch
    brk_seq.[ch]    clock, steps, quantise, swing, looper, pattern chain
    brk_gen.[ch]    the generator (complexity, anchor, roll, fill, retrig)
    brk_fx.[ch]     ring mod, stereo HPF, flanger, degrader, DJ filter, comp/limiter, delay
    kick.[ch]       the four-layer kick (§11b)
    perc.[ch]       the snare and the hat (§11b, K-10)
tools/
  prep_breaks.py    WAV → slices → ADPCM → bank image
  fm1_breaks.py     upload / dump / dry-run over USB-MIDI
tests/
  engine/           host unit tests for dsp/ (plain gcc, no hardware)
  scenarios/        fm1-base host-simulator scripts (keys in → audio + screenshots out)
```

The engine in `app/dsp/` has **no platform dependencies**, so it builds and is tested with plain `gcc`
on any computer, and in the browser emulator.

### 8.2 Memory plan

| Region | Use | Budget |
| --- | --- | --- |
| Flash: app slot (581 KB) | code, UI assets, the built-in breaks | ≤ 450 KB planned; 3 Nov 2026: 552.6 KB with Bluetooth MIDI and audio and 8 breaks (577.9 before: fm1-base updated to 2d8ed74 with `unity_opt = "z"` and `boot_pack`, the platform screens drawn in CHOPPAH's faces (`APP_SYS_TEXT`), the soundboard out) |
| Flash: 0x97000–0xD9FFF + XDATA1 0xE5000–0xFBFFF | break bank (8 slots) | ≤ 356 KB |
| Flash: 0xDA000, 0xDC000, 0xFC000 | store objects: patterns, panel calibration, settings | 2 sectors each |
| Pool RAM (336 KB) | screen canvas 240 × 96 (45 KB, drawn in strips); **active break decoded to int16 PCM**: 2 × 112 KB (current + next/B-loop, so switching is instant); FX delay line 40 KB; scratch 8 KB | ≤ 320 KB |
| `.data/.bss` (96 KB) | engine state, patterns in RAM, UI | ≤ 64 KB |

**Why decode to RAM:** ADPCM can't be read backwards or from any sample, while scrub, reverse, roll and
freeze all need random access. A 112 KB buffer holds 2.6 s of 22.05 kHz mono (1.5 bars of the Amen at
its native tempo) or 1.3 s at 44.1 kHz; a 2-bar break at 22.05 kHz needs 154 KB, so long breaks take both
buffers (no instant switching for those). M1 uses one 128 KB buffer. The prep tool chooses the rate per break to fit; 22.05 kHz is the
default (it's also the jungle sound).

**Flash budget example:** IMA ADPCM at 22.05 kHz = 11 KB/s → 360 KB ≈ 33 s of breaks ≈ 8 × 2-bar breaks.

### 8.3 Bank format (v1)

Defined in `app/dsp/brk_bank.h` and written by `tools/prep_breaks.py`: a 16-byte header (`CHB1`, version,
slot count, data size, CRC-32 of everything after it), a slot table of 168-byte entries (name, BPM ×100,
rate, length, data offset and size, bars, slice count, 33 slice offsets), then each slot's IMA ADPCM. A break
decodes whole into RAM from its start, so no per-slice decoder state is stored. Written verify-then-commit:
data first, header last, so a cut upload leaves the old header valid or nothing (A-62).

### 8.4 Persistence (store objects)

| Object | Content | Size |
| --- | --- | --- |
| OBJ_SETTINGS (0xFC000) | globals, MIDI, last break/pattern/tempo, FX state, the drums. Magic CHP7 (3 Nov 2026: the soundboard's and the kick's steps out, the snare and hat in, so older saves start at the defaults once); the struct only grows at the end and a shorter save of CHP7 loads into the front (the rest keeps its defaults) | < 1 KB |
| OBJ_PAT (0xDA000) | 16 patterns × (32 steps × 4 bytes + 3 lanes) | ~1.6 KB (fits 3840 B max) |
| OBJ_SONG | chain | < 256 B |
| OBJ_PANEL (0xDC000) | panel calibration (platform's) | |
| OBJ_BLE (0xDE000) | Bluetooth pairings (platform's); RESET ALL keeps them | |

### 8.5 Timing

- Clock: internal BPM or MIDI clock (24 ppqn), smoothed; position in samples (double-free: 32.32 fixed point).
- Each render block computes the step boundaries that fall inside it and starts voices at the exact frame.
- UI runs in `app_frame` (~60 Hz); UI → engine through a lock-free event queue; engine → UI through a
  snapshot struct (playhead, slice, levels).

---

## 9. Non-functional requirements

| ID | Requirement | Target |
| --- | --- | --- |
| N-1 | No audio dropouts | 0 xruns in a 1-hour soak with all FX and 4 voices (`plat_xruns`) |
| N-2 | Render load | < 70 % worst case on one core (`plat_cpu_pct`) |
| N-3 | Latency key → sound | < 10 ms free-play; quantised: next step |
| N-4 | Boot to playable | < 2 s |
| N-5 | Flash writes never interrupt playback unexpectedly | saves only on SAVE / stop; show a "saving" note (writes stall audio briefly) |
| N-6 | Tests | engine unit tests + host scenarios run on every change (CI on GitHub Actions) |
| N-7 | Licence | MPL-2.0 (pending §11 Q3) |
| N-8 | Radio | never enabled (`ble = false`) |

---

## 10. Install, update and recovery

- **Install:** `python3 base/tools/fm1_install.py app/build/choppah.fwsc` over USB-MIDI, or the generated
  web installer page (Chrome/Edge). Update mode on the FM-1: hold **OCT− + OCT+ for 5 s**.
- **Rollback:** the web installer can put M-VAVE's own firmware back. Keep a stock firmware file locally
  before the first flash.
- **The update screen** (3 Nov 2026): while the package is written the FM-1 shows CHOPPAH's own: black, the slice
  mark filling in amber with the write, UPDATING, DO NOT UNPLUG, a bar of amber segments. It is the update loader's
  screen (felucca-bsp `loader/ldr_screen.c`, no hook): `build.sh` swaps in `app/loader/ldr_screen.c` for device builds
  and restores felucca-bsp's after; only the drawing differs (the panel's start, the functions, RAM-only buffers as
  the original). The loader ships in the package, so the screen shows when that package is installed.
- **Safe mode:** fm1-base starts in safe mode after two failed boots, and the installer can still reach it.
- **Last resort:** if the chip's own update mode shows up (USB 4C4A:8057), `base/bsp/tools/fm1_rescue.sh`
  restores stock firmware from a Mac.
- The single-bank flash has no proven recovery for an interrupted write: never unplug during an update,
  and flash with a charged battery.

---

## 11. Open questions

| # | Question | Default if not decided |
| --- | --- | --- |
| Q1 | **Built-in breaks.** The Amen and other recorded breaks are copyrighted recordings; X0X ships none. Ship user-loaded only, plus a synthesised "Amen-like" break played by an internal kit? | **Decided 30 Oct 2026:** five synthesised styles plus 12 of Cyberworm's royalty-free Amens. **Changed 1 Nov 2026 (Laurens):** the synthesised styles out (kept only as the fallback of a build without a bank), and 8 classic breaks from the records, 2 bars at 22.05 kHz (360 KB): Amen, Funky Drummer, The Worm, Think, Cold Sweat, Hot Pants, Apache, Sport; Rotary Connection and Skull Snaps left out for room. Commercial recordings, published by the owner's decision. The PCM buffer grew to 106,496 samples for the slow ones |
| Q2 | Name: CHOPPAH / BREAK CHOPPAH / AMEN-1? | CHOPPAH |
| Q3 | Licence: MPL-2.0 (like fm1-base) or GPL-3.0 (needed if we port GPL code such as X0X's BB Gen port)? | MPL-2.0, write the generator from scratch |
| Q4 | Default sample rate 22.05 kHz (more breaks, crunchier) or 32 kHz (cleaner)? | 22.05 kHz, per-break override |
| Q5 | Package identity `id_prefix`: needs a unique FM-1_ number | `FM-1_86` (check the community list before release) |
| Q6 | Theme and splash (e.g. Disco in Paradise branding)? | Black / amber |

---

## 11a. Soundboard (built 30 Oct 2026, removed 3 Nov 2026)

ENV was a soundboard of 16 synthesised sound-system effects (air horn, siren, rewind…) over the break. It was taken
out on 3 Nov 2026 with the REWIND pull-up, for the pattern sequencer and the snare and hat (ENV now opens SNARE / HAT).

## 11b. Drums: kick (built 1 Nov 2026), snare and hat (3 Nov 2026)

A synthesised kick over the break, from the Gabber Kick Designer brief: four layers summed into a drive and a
clipper, on the pattern's kick lane (B-20), through the FX chain or around it. `app/dsp/kick.c` (platform-free, its
own `o2` unit); settings in OBJ_SETTINGS (136 B).

| ID | Requirement | Pri | Acceptance |
| --- | --- | --- | --- |
| K-1 | **Four layers:** SUB (a sine dropping from 3× to 30–90 Hz, saturated by TONE, 60–1500 ms), PUNCH (a sine swept down from up to 18×, 50–200 Hz, 20–400 ms), GRIT (FM at 1.41× into a drive, noise by TONE, 40–400 Hz, 20–800 ms), CLICK (high-passed noise against a ringing click, 1–12 kHz, 1–40 ms); each LEVEL, PITCH, DECAY (to −40 dB), TONE | P0 | *Done; engine tests: each layer alone sounds, SUB's pitch within 10 %, DECAY lengthens the tail* |
| K-2 | **Layer FX:** per layer OFF / DRIVE (gain, tone) / CRUNCH (bits 15–3, rate) / FILTER (low-pass 60 Hz–11.6 kHz, resonance) / RING MOD (30 Hz–1.9 kHz) with WET | P0 | *Done; every layer through every effect bounded* |
| K-3 | **INTENSITY:** the sum's drive (0.3–30×) into a soft clip, turning hard over half (the distorted gabber kick), made up to full scale; VOLUME | P0 | *Done; INTENSITY raises the body* |
| K-4 | **KICK on EDIT** (since B-48 ALGORITHM turns its parts: MIX, each layer, its FX, MACRO, OUT; before, EDIT again stepped MIX (K1–K4 the layers' levels) → LAYER (LEVEL PITCH DECAY TONE) → LAYER FX (EFFECT, A, B, WET) → MACRO (SUB, PUNCH, GRIT, INTENSITY) → OUT (VOLUME, ROUTE); ALGORITHM the layer; the strip shows the kick's shape (600 ms), the layers' levels, the 16 steps with the playhead | P0 | *Done; simulator scenario kick.txt* |
| K-5 | **Steps** (the pattern's kick lane since 3 Nov 2026): on the KICK page the white keys toggle the kick on the bar's 16 steps (empty by default since 3 Nov 2026, was four to the floor; LEDs show them, the step playing flipped). The engine marks each step's sample offset (`brk_step_events`) so the kick lands sample-accurate, swing included | P0 | *Done; engine test: 16 events a bar, a step apart, places 0–15* |
| K-6 | **Presets:** PRESETS loads a built-in kick (909, TECHNO, EARLY HC, ROTTERDAM the default, INDUSTRIAL, DISTORTO); the steps, routing and volume stay; SAVE keeps the kick with the settings | P0 | *Done; six presets in range and distinct* |
| K-7 | **Routing** (the kick, the snare and the hat together since 3 Nov 2026): through the FX chain with the break (default) or around it (joins after the chain, into the limiter, thrown nowhere); never through the break's DJ filter (B-34); MIXER GROOVE K2 (B-44; was also SEL + EDIT and OUT K2) | P1 | *Done* |
| K-8 | **MIDI:** note 36 (C1) note-on on any channel plays the kick at the next block, also while stopped | P1 | *Done; scenario: a note sounds while stopped* |
| K-9 | Retrigger without clicks: the kick still sounding fades out under the new hit; no work while silent | P0 | *Done; engine test* |
| K-10 | **SNARE / HAT on EDIT** (on ENV until B-48; `app/dsp/perc.c`): SNARE two sines (1 : 1.62) with a pitch drop, band-passed noise and a crack (LEVEL, TUNE 120–400 Hz, DECAY 60–700 ms, TONE, SNAP, DRIVE); HAT six squares at the 808's ratios plus noise through two high-passes (LEVEL, TUNE, DECAY 15–900 ms, METAL / NOISE, CUT, DRIVE); four presets each (909, TIGHT, FAT, GABBER; CLOSED, 808, OPEN, TRASH); ALGORITHM the voice, ENV again SOUND / SHAPE, the white keys its lane; MIXER K3 PERC; MIDI 38, 42 / 44 / 46 | P1 | *Done; engine tests: presets bounded, the snare's body at its tune; scenario perc.txt* |
| K-10a | **The breaks' snares** (BREAK KAP FM-1, 21 Dec 2026): `tools/prep_snares.py` cuts a snare from each of eight breaks (AMEN, THINK, DRUMMER, SKULL, HOT PANTS, COLD SWEAT, SPORT, THE WORM: the hit on beat 2 or 4 with the cleanest tail, 22,050 Hz IMA ADPCM, ~10 KB in all) into `app/snare_data.h` (generated by `./build.sh`); PRESETS on the snare turns 909 … GABBER, then them (`snsamp`, appended to the settings; the Amen's at the start and for older saves); perc.c's sample path plays it (TUNE ±12 semitones, DECAY a fade, TONE LP / HP) | P1 | *Done; scenario snaresamp.txt* |
| A-90 | **SONGS** (BREAK KAP FM-1, 21 Dec 2026; `app/ui/song.c`): SEL + HOME; 15 songs on the white keys, each three sectors of the data area from 0xA5000 (header SNG1, CRC; set, pats, pevs, psn as in RAM; the break by its name); a key shows, again loads (playing: at the loop's end); SAVE keeps (another's song: twice); SEL + REC twice clears; GLOBAL kept on a load; `set.song` appended | P1 | *Done; scenario songs.txt* |
| K-11 | **RESET ALL** (GLOBAL's second part, K4 turned twice within 3 s): every setting and all 16 patterns back to the defaults, the first break, saved at once; Bluetooth pairings kept; then a full-screen LOBOTOMIZED picture (a brain, an ice pick, the frontal lobe gone grey, a flatline: drawn from shapes, no image in flash) for 3 s or until a key or button | P1 | *Done; scenario reset.txt* |

From the brief and not built: a per-kick master chain of its own (the kick goes through CHOPPAH's chain instead,
which now has MB COMP and CLIP, A-49), separate envelope pages per layer, a preset browser with categories and
user presets (the kick is saved with the settings), and the overload guard (E-7, still open).

## 12. Future (post v1)

- Bass layer: sub / reese with 16-step note lane, sidechained to the kick slices.
- Time-stretch mode (E-5) and slice-level timestretch.
- Two-deck mode: two breaks crossfaded on K4, DJ-style.
- Ableton Link (not possible without Wi-Fi: out unless radio policy changes).
- Kit mode: one-shots on the black keys (stabs, hoovers) alongside the break.

---

## 13. Milestones

| Milestone | Scope | Exit criteria |
| --- | --- | --- |
| **M0 Pipeline** | fm1-base bootstrapped, app builds, flashes, restores to stock | App boots on the FM-1 showing CHOPPAH; stock restore tested once |
| **M1 Break player** | Bank format, ADPCM decode to pool, 1 built-in break, 16 slices on white keys, play/stop, tempo, repitch, fades | A-1, A-3, A-4, A-6, A-37 pass on device. *Built and simulator-tested 30 Oct 2026 (image 352 KB, pool 210 KB): engine, all pads, 4 FX + DJ filter + limiter, plus an 8-break Amen bank built into the image (Cyberworm's royalty-free cw_amen loops from archive.org, 22.05 kHz ADPCM, 16 slices each) chosen on ALGORITHM. Flashed to the FM-1 30 Oct 2026 (FM-1_8600); on-device acceptance checks still to run.* |
| **M2 Sequencer + generator** | Steps, swing, generator, randomize, tap tempo, patterns, persistence | A-7, A-10, A-11, A-38, B-14, B-20, B-21 |
| **M3 Remix FX + looper** | Freeze, reverse gate, retrigger, RMX, step random, pitch ±, looper with overdub | §4.3, §4.4 P0 rows |
| **M4 DSP** | Ring mod, stereo HPF, flanger, degrader, master DJ filter + limiter; overload guard | §4.5 P0 rows, N-1, N-2 |
| **M5 Breaks** | prep tool (built); one break of your own, from the site's break manager (14 Nov 2026, v1.4) | §4.7 |
| **M6 Performance mode** | Black-key pads, hold-to-loop, scrub, tape stop, p-locks, chains | §5 P0 rows |
| **M7 MIDI + sync** | Clock in/out, note/CC maps, USB audio recording flow | §4.8 |
| **M8 Release 1.0** | Manual, help cards, emulator, web installer, soak test | All P0 + N-1..N-6 |

---

## 14. References

- Amen Break Generator (Revived), App Store listing: feature reference for §4
- fm1-base: https://github.com/charlesvestal/fm1-base (platform, MPL-2.0)
- felucca-bsp: https://github.com/hugelton/felucca-bsp
- X0X for the FM-1 (break part based on BB Gen): https://github.com/charlesvestal/fm1-x0x
- M-VAVE FM1 Open (official SDK, V14): https://github.com/m-vave/fm1_open
- FM-1 reverse engineering: https://github.com/AL-255/FM-1-RE
- Awesome FM-1: https://github.com/cicloid/awesome-fm-1

---

## BREAK KAP FM-1 (this fork)

- No demo (B-54), no SCÈNE (29 Nov 2026): MOUSTIQUE and PANTIN were here from 18 to 29 Nov and are gone; the screen stays
  as it is when left alone, HOME held does nothing more; a held pad shows ZOOM (A-80). The demo's scratch in the pool
  stays (demo.c: the screen reader's text, the break manager's SysEx). SPORT left the built-in bank to make room.
