/* SPDX-License-Identifier: MPL-2.0 */
/* BREAK KAP FM-1: no demo any more (29 Nov 2026: MOUSTIQUE and PANTIN gone, and SCÈNE with them; a pad held shows
 * ZOOM, pads.c). What is left is the demo's scratch in the pool, which the screen reader's text and the break manager's
 * SysEx use (main.c sp_buf, app_sysex). (Part of app.c's unity: included there in order, after screen.c.) */
static union {
    float stars[3 * 48];
} demo_sky PLAT_POOL;
