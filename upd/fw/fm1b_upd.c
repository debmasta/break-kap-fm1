/* SPDX-License-Identifier: GPL-3.0-only */
/* FLY SWITCH BT: the update from a phone over Bluetooth LE, the firmware's side (fm1-base's main_fm1.c includes it
 * with FM1B_UPD, fm1.toml upd_ble). GLO > BLUETOOTH, K3 turned left twice, resets into a boot of its own (the flag
 * below, in .noinit): the screen and the keys until the install starts. What keeps running while the flash is written
 * over (the radio, its own BLE stack, the frames, the writes) is ../upd_ble.c, a unit the linker puts first in the
 * flash (app_packed.ld .upd_text); this side hands it the flash driver's RAM functions, the pool (nothing of FRASIL
 * runs in this boot) and the write of the last sectors (RAM code, then a reset).
 * The page: debmasta.github.io/playloop-fm/nuage-maj/ (the same as NUAGE's, PlayLoop's, Jean-Michel's). */
#include "upd_ble.h"

volatile uint32_t upd_flag __attribute__((section(".noinit")));

/* ---- the last sectors (the head, upd_ble.c's own): RAM code only (.app_ram: it calls the flash driver's RAM
 * functions, nothing else), the interrupts off, then the reset */
FM1_INLINE void upd_reboot_inl(void)           /* fm1_reboot: P33 "or" PR_PWR, 0x10 */
{
    FM1_P33_CON &= ~(1u << 8);
    FM1_P33_CON |= 1u << 0;
    fm1__p33_xfer_inl((uint8_t)((1u << 5) | ((FM1_P3_PR_PWR >> 8) & 3u)));
    fm1__p33_xfer_inl((uint8_t)FM1_P3_PR_PWR);
    fm1__p33_xfer_inl(0x10);
    FM1_P33_CON &= ~((1u << 0) | (1u << 8));
}
__attribute__((section(".app_ram"), noinline, used))
static void upd_write_ram(const struct upd_job *job, uint32_t n, uint8_t *chk)
{
    uint32_t j, took;
    fl_app_open = 1;                           /* (the RAM driver may write the app area: unity.c FL_RANGE_OK) */
    for (j = 0; j < n; j++) {
        uint32_t off = job[j].off, tries, p, i;
        const uint8_t *src = job[j].src;
        for (tries = 0; tries < 3u; tries++) {
            int bad = 0;
            fm1_wdt_feed_inl();
            if (fl_erase4k_ram(off, &took)) bad = 1;
            for (p = 0; p < 4096u && !bad; p += 256u)
                if (fl_prog_ram(off + p, src + p, 256u, &took)) bad = 1;
            fm1_wdt_feed_inl();
            for (p = 0; p < 4096u && !bad; p += 256u) {
                (void)fl_read_ram(off + p, chk, 256u);
                for (i = 0; i < 256u; i++) if (chk[i] != src[p + i]) bad = 1;
            }
            if (!bad) break;
        }
    }
    fm1_busy_us_inl(20000u);
    upd_reboot_inl();
    for (;;) ;                                 /* (the watchdog, if the reset did not come) */
}

/* ---- the screen: a few lines, redrawn when they change */
static void upd_line(uint32_t y, int face, const char *s, uint16_t c)
{
    lcd_fill(0, y, 240, 22, C_BLACK);
    sys_box(0, y, 240, face, s, c, 1);
}
static char *upd_num(char *q, uint32_t v)
{
    char t[10];
    int k = 0;
    do t[k++] = (char)('0' + v % 10u); while ((v /= 10u) && k < 10);
    while (k) *q++ = t[--k];
    *q = 0;
    return q;
}
static char *upd_cat(char *q, const char *s) { while (*s) *q++ = *s++; *q = 0; return q; }

static void upd_draw(uint32_t ms, uint32_t *sig)
{
    const struct upd_info *u = upd_get();
    char b[40], *q;
    uint32_t blink = (ms / 500u) & 1u;
    uint32_t s = (uint32_t)u->st | (uint32_t)u->link << 3 | blink << 4 | (uint32_t)u->want << 5 | (u->lost & 0xFFu) << 20;
    if (s == *sig)
        return;
    *sig = s;
    upd_line(84, SYS_S, u->link ? "PHONE CONNECTED" : blink ? "WAITING FOR THE PHONE" : "", C_WHITE);
    b[0] = 0;
    if (u->st == UPD_ASK) {
        q = upd_num(b, u->want);
        upd_cat(q, " SECTORS TO WRITE");
    }
    upd_line(120, SYS_S, b, C_WHITE);
    upd_line(150, SYS_S, u->st == UPD_ASK ? "PLAY: INSTALL" : "", C_HI);
    b[0] = 0;
    if (u->lost) {
        q = upd_cat(b, "LINK LOST ");
        upd_num(q, u->lost);
    }
    upd_line(180, SYS_S, b, C_GRAY);
}

extern uint32_t _upd_bss[] __attribute__((weak)), _upd_bss_end[] __attribute__((weak));

static void upd_main(void)
{
    static struct upd_hw hw;
    uint32_t prev = 0, sig = 0xFFFFFFFFu, home, play, *z;
    char b[32];
    for (z = _upd_bss; z < _upd_bss_end; z++)  /* the unit's RAM when the link puts it apart (app.ld .upd_bss): zeroed
                                                * here, the boot does not */
        *z = 0;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    sys_box(0, 12, 240, SYS_B, "FLY SWITCH BT", C_HI, 1);
    sys_box(0, 210, 240, SYS_S, "HOME: BACK TO " APP_NAME, C_GRAY, 1);
    fm1_input_init();
    panel_init();
    bootguard.pending = 0;                     /* (this boot is not a loop: HOME or a power-off ends it) */
    hw.erase = fl_erase4k_ram;
    hw.prog = fl_prog_ram;
    hw.read = fl_read_ram;
    hw.finish = upd_write_ram;
    hw.mem[0] = (uint8_t *)_pool_start;        /* the pool: nothing of the app runs in this boot */
    hw.len[0] = (uint32_t)((uint8_t *)_pool_end - (uint8_t *)_pool_start);
    upd_ble_start(&hw, 0, 0);                  /* (a random address; the SDK board's trims, as NUAGE's) */
    upd_cat(upd_cat(b, "NAME "), upd_name());
    sys_box(0, 48, 240, SYS_S, b, C_WHITE, 1);
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    upd_ble_irqs(1);
    home = 1u << panel.btn[B_HOME];
    play = 1u << panel.btn[B_PLAY];
    for (;;) {
        uint32_t m = fm1_ticks() / (1000u * FM1_TICKS_PER_US), bt, down;
        fm1_wdt_feed();
        upd_service();
        fm1_input_scan();
        bt = fm1_in.buttons;
        down = bt & ~prev;
        prev = bt;
        if (down & home) {
            upd_say('q');
            fm1_delay_ms(100);
            fm1_clock_restore();
            fm1_reboot();
        }
        if ((down & play) && upd_get()->st == UPD_ASK) {
            lcd_fill(0, 0, 240, 240, C_BLACK);
            sys_box(0, 60, 240, SYS_B, "INSTALLING", C_HI, 1);
            sys_box(0, 100, 240, SYS_S, "DO NOT TURN OFF", C_WHITE, 1);
            sys_box(0, 124, 240, SYS_S, "IT RESTARTS BY ITSELF", C_WHITE, 1);
            sys_box(0, 200, 240, SYS_S, "RED: OPEN THE PAGE AGAIN", C_GRAY, 1);
            lcd_sync();
            fl_app_open = 1;                   /* (the RAM driver may write the app area from now on) */
            upd_stream();                      /* (never comes back: from here only upd_ble.c and RAM code run) */
        }
        upd_draw(m, &sig);
    }
}

/* GLO > BLUETOOTH: reset into the update (app.c bt_turn) */
void plat_upd_enter(void)
{
    app_panic();
    fm1_audio_stop();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    sys_box(0, 100, 240, SYS_B, "FLY SWITCH BT", C_HI, 1);
    lcd_sync();
    usb_detach();
    fm1_delay_ms(30);
    radio_clean_exit();
    upd_flag = UPD_MAGIC;
    bootguard.pending = 0;
    fm1_clock_restore();
    fm1_reboot();
}
