/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Host test of vxd_main.c state machine + RP2040-exact LPT wire decoder for all modes. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Include the real VxD logic with mocked Ring-0 VMM/VPICD/VTD services. */
#include "../vxd/vxd_main.c"

/* RP2040 pin bits matching rp2040/rp2040_hal.h and tests/rp2040/board.mjs. */
#define LPT_STROBE   (1u << 9)
#define LPT_AUTOFEED (1u << 10)
#define LPT_INIT     (1u << 11)
#define LPT_SELIN    (1u << 12)

typedef struct {
    s2l_u32 lpt_lines;
    s2l_u32 lpt_prev;
    s2l_u32 features;
    int     querying;
    int     corrupt;
    s2l_u16 words[16400];
    int     word_cnt;
    int     switch_after_chunk;
    int     covox_samples[64];
    int     covox_cnt;
    int     stereo_l[64], stereo_r[64];
    int     stereo_l_cnt, stereo_r_cnt;
    int     dss_samples[64];
    int     dss_cnt;
    s2l_u8  hw_mode;

    /* VMM mocks */
    s2l_u16 vmm_ver;
    s2l_u16 busy_port;
    int     remove_calls;
    int     install_calls;
    int     enable_calls;
    int     disable_calls;
    int     trapped[65536];
    int     enabled[65536];
    int     irq8_fail;
    int     irq8_active;
    int     irq9_busy;
    int     irq9_active;
    int     pending;
    s2l_u32 vm, now;
    int     dss_timer_active;
} sim_t;

static sim_t S;

static void sim_capture(void) {
    s2l_u32 now  = S.lpt_lines;
    s2l_u32 prev = S.lpt_prev;
    s2l_u32 rose = now & ~prev;
    s2l_u32 fell = prev & ~now;
    s2l_u16 word = (s2l_u16)((now & 0xFFu) | ((now & LPT_STROBE) ? 0x100u : 0u));
    S.lpt_prev = now;

    if ((now & (LPT_STROBE | LPT_AUTOFEED | LPT_INIT | LPT_SELIN)) == (LPT_STROBE | LPT_INIT)) {
        s2l_u8 b = (s2l_u8)now;
        if (b == S2L_QUERY) S.querying = 1;
        if ((b & 0xC0u) == 0xC0u) {
            S.hw_mode = (s2l_u8)(((b >> 1) & 0x1Fu) - 2u);
            S.word_cnt = 0;
        }
        return;
    }
    if (S.querying) {
        S.querying = 0;
        return;
    }

    switch (S.hw_mode) {
    case SND2LPT_DEV_STEREO:
        if (rose & LPT_AUTOFEED) S.stereo_l[S.stereo_l_cnt++] = (int)(now & 0xFFu);
        if (rose & LPT_STROBE)   S.stereo_r[S.stereo_r_cnt++] = (int)(now & 0xFFu);
        break;
    case SND2LPT_DEV_DSS:
        if (rose & LPT_SELIN)    S.dss_samples[S.dss_cnt++] = (int)(now & 0xFFu);
        break;
    case SND2LPT_DEV_OPL2:
        if (fell & LPT_INIT)     S.words[S.word_cnt++] = word;
        break;
    case SND2LPT_DEV_OPL3:
        if (fell & LPT_INIT) {
            if ((now & LPT_SELIN) && !(now & LPT_STROBE)) word |= 0x200u;
            S.words[S.word_cnt++] = word;
        }
        break;
    case SND2LPT_DEV_TND:
        if ((rose & LPT_INIT) && (now & LPT_STROBE)) S.words[S.word_cnt++] = word;
        break;
    case SND2LPT_DEV_CMS:
        if (fell & LPT_INIT) {
            if (!(now & LPT_SELIN))    S.words[S.word_cnt++] = word;
            if (!(now & LPT_AUTOFEED)) S.words[S.word_cnt++] = (s2l_u16)(0x200u | word);
        }
        break;
    case SND2LPT_DEV_MT32:
    case SND2LPT_DEV_CM32L:
    case SND2LPT_DEV_MIDI:
        if (rose & LPT_INIT)     S.words[S.word_cnt++] = word;
        break;
    case SND2LPT_DEV_SID:
    case SND2LPT_DEV_AY: {
        s2l_u32 low = ~now & (LPT_SELIN | LPT_AUTOFEED | LPT_INIT);
        if ((fell & LPT_SELIN) && low == LPT_SELIN) S.words[S.word_cnt++] = word;
        else if ((fell & LPT_INIT) && low == LPT_INIT) S.words[S.word_cnt++] = (s2l_u16)(0x400u | word);
        break;
    }
    }
}

s2l_u32 vxd_get_vmm_version(void) { return S.vmm_ver; }
int vxd_install_io_handler(s2l_u32 port) {
    S.install_calls++;
    if (S.busy_port && port == S.busy_port) return 0;
    S.trapped[port] = 1;
    S.enabled[port] = 1;
    return 1;
}
void vxd_remove_io_handler(s2l_u32 port) {
    S.remove_calls++;
    S.trapped[port] = 0;
    S.enabled[port] = 0;
}
void vxd_enable_trapping(s2l_u32 port)  { S.enable_calls++;  S.enabled[port] = 1; }
void vxd_disable_trapping(s2l_u32 port) { S.disable_calls++; S.enabled[port] = 0; }
s2l_u32 vxd_set_timeout(s2l_u32 ms, s2l_u32 which) { (void)ms; return which + 10u; }
void vxd_cancel_timeout(s2l_u32 handle) { (void)handle; }
s2l_u32 vxd_get_profile_hex(const char *s, const char *k, s2l_u32 d) { (void)s; (void)k; return d; }
s2l_u32 vxd_get_profile_dec(const char *s, const char *k, s2l_u32 d) { (void)s; (void)k; return d; }
s2l_u32 vxd_get_profile_bool(const char *s, const char *k, s2l_u32 d) { (void)s; (void)k; return d; }
s2l_u32 vxd_vpicd_virt_irq8(void) { if (S.irq8_fail) return 0u; S.irq8_active = 1; return 1u; }
void vxd_vpicd_mask(s2l_u32 h)   { (void)h; }
void vxd_vpicd_unmask(s2l_u32 h) { (void)h; }
s2l_u32 vxd_vpicd_virt_irq9(void) {
    if (S.irq9_busy) return 0;
    S.irq9_active = 1;
    return 2;
}
void vxd_vpicd_request(s2l_u32 h, s2l_u32 vm, int high) {
    assert(S.irq9_active && h == 2 && vm == S.vm && high != S.pending);
    S.pending = high;
}
s2l_u32 vxd_dos_vm(void) { return S.vm; }
s2l_u32 vxd_time_ms(void) { return S.now; }
void vxd_vpicd_unhook(s2l_u32 h) {
    if (h == 2) { assert(!S.pending); S.irq9_active = 0; }
    else S.irq8_active = 0;
}
void vxd_vtd_begin_min(s2l_u32 ms) { (void)ms; S.dss_timer_active = 1; }
void vxd_vtd_end_min(s2l_u32 ms)   { (void)ms; S.dss_timer_active = 0; }
void *vxd_heap_alloc(s2l_u32 size) { return calloc(1u, size); }
void vxd_heap_free(void *ptr)      { free(ptr); }
s2l_u32 vxd_pushf_cli(void) { return 0u; }
void vxd_popf(s2l_u32 f) {
    (void)f;
    if (S.switch_after_chunk && S.word_cnt == SND2LPT_MIDI_MAX_CHUNK) {
        s2l_u8 note[] = { 0x91, 60, 100 };
        S.switch_after_chunk = 0;
        start_mode_switch(SND2LPT_DEV_CM32L);
        assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, note, sizeof(note), NULL, 0, NULL) == SND2LPT_OK);
    }
}

s2l_u32 vxd_inb(s2l_u32 port) {
    static int ack_tog;
    if (port == 0x379u) {
        if (S.querying) {
            unsigned sel = S.lpt_lines & 255u;
            unsigned inv = (sel & 0x40) != 0;
            unsigned bit = (S.features >> ((sel + inv) & 31)) ^ inv;
            if (S.corrupt && sel == 72u) bit ^= 1;
            return (bit & 1u) << 6;
        }
        if (S.hw_mode == SND2LPT_DEV_DSS) return 0x00u; /* FIFO has space */
        ack_tog ^= 1;
        return ack_tog ? 0x00u : 0x40u;
    }
    return 0xFFu;
}

void vxd_outb(s2l_u32 port, s2l_u32 val) {
    if (port == 0x378u) {
        S.lpt_lines = (S.lpt_lines & ~0xFFu) | (val & 0xFFu);
        if (S.hw_mode == SND2LPT_DEV_COVOX && !S.querying) S.covox_samples[S.covox_cnt++] = (int)(val & 0xFFu);
        sim_capture();
    } else if (port == 0x37Au) {
        S.lpt_lines = (S.lpt_lines & ~0x1E00u) | (((val ^ 0x0Bu) & 0x0Fu) << 9);
        sim_capture();
    }
}

static void reset_sim(s2l_u16 vmm_ver) {
    memset(&S, 0, sizeof(S));
    S.vmm_ver = vmm_ver;
    S.features = S2L_FEATURES(0x1FFF, 0x1FFF);
    S.hw_mode = SND2LPT_DEV_OFF;
    vxd_exit();
    vxd_init();
    /* Finish initial switch timers. */
    vxd_switch_timer();
    vxd_switch_timer();
}

static void test_win9x_conflict_and_off(void) {
    snd2lpt_status_t st;
    s2l_u8 mode;
    reset_sim(0x040A); /* Win98 */
    assert(S.trapped[0x330] && S.trapped[0x331]);

    /* Switch to Off -> removes 0x330..0x331 handlers cleanly. */
    mode = SND2LPT_DEV_OFF;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL) == SND2LPT_OK);
    assert(!S.trapped[0x330] && !S.trapped[0x331]);
    assert(S.remove_calls >= 2);

    /* Simulate real MIDI card owning 0x331 -> rollback 0x330 and report conflict! */
    S.busy_port = 0x331;
    mode = SND2LPT_DEV_MIDI;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL) == SND2LPT_ERR_CONFLICT);
    assert(st.conflict_port == 0x331);
    assert(!S.trapped[0x330]); /* Rolled back! */
    printf("PASS win9x trapping & conflict rollback\n");
}

static void test_win31_no_remove(void) {
    snd2lpt_status_t st;
    s2l_u8 mode;
    reset_sim(0x030A); /* Win 3.1 */
    assert(S.remove_calls == 0);
    assert(S.enabled[0x330] && !S.enabled[0x388]);

    mode = SND2LPT_DEV_OPL2;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL) == SND2LPT_OK);
    assert(S.remove_calls == 0); /* MUST NEVER call Remove_IO_Handler on Win3.1! */
    assert(!S.enabled[0x330] && S.enabled[0x388] && S.enabled[0x389]);
    assert(!S.enabled[0x38A] && !S.enabled[0x38B]);
    mode = SND2LPT_DEV_OPL3;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL) == SND2LPT_OK);
    assert(S.enabled[0x388] && S.enabled[0x389] && S.enabled[0x38A] && S.enabled[0x38B]);

    mode = SND2LPT_DEV_OFF;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL) == SND2LPT_OK);
    assert(S.remove_calls == 0);
    assert(!S.enabled[0x330] && !S.enabled[0x388]);
    printf("PASS win3.1 global trapping (no Remove_IO_Handler)\n");
}

static void test_roland(void) {
    static s2l_u8 sysex[16384 + 10] = { 0xF0, 0x41, 0x10, 0x16, 0x12, 8, 0, 0 };
    s2l_u8 mode;
    unsigned i;
    sysex[sizeof(sysex) - 2] = 120;
    sysex[sizeof(sysex) - 1] = 0xF7;
    reset_sim(0x0400);
    g_cfg.flags |= SND2LPT_FLAG_AUTO_MIDI;
    /* A canceled switch must not send a partial dump to the next device. */
    mode = SND2LPT_DEV_CM32L;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
    assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, sysex, 8, NULL, 0, NULL) == SND2LPT_OK);
    mode = SND2LPT_DEV_MT32;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
    vxd_switch_timer(); vxd_switch_timer();
    assert(S.hw_mode == mode && S.word_cnt == 0);

    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
    assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, sysex, 8, NULL, 0, NULL) == SND2LPT_OK);
    assert(g_midi_pending && g_midi_count == 8);
    mode = SND2LPT_DEV_OFF;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
    assert(!g_switch_to && !g_midi_count && !g_midi_pending);
    mode = SND2LPT_DEV_MT32;

    /* No partial writes when the switch buffer is full. Reset cancels the dump. */
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
    for (i = 0; i < MIDI_PENDING_SIZE; i += SND2LPT_MIDI_MAX_CHUNK) {
        assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, sysex, SND2LPT_MIDI_MAX_CHUNK, NULL, 0, NULL) == SND2LPT_OK);
    }
    assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, sysex, 1, NULL, 0, NULL) == SND2LPT_ERR_BUSY);
    assert(vxd_handle_api(SND2LPT_FN_MIDI_RESET, NULL, 0, NULL, 0, NULL) == SND2LPT_OK);
    vxd_switch_timer(); vxd_switch_timer();
    assert(S.word_cnt == 0 && !g_midi_pending);

    /* A switch between chunks must preserve the first note for the new model. */
    start_mode_switch(SND2LPT_DEV_MT32);
    for (i = 0; i < 2; ++i) {
        assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, sysex, SND2LPT_MIDI_MAX_CHUNK, NULL, 0, NULL) == SND2LPT_OK);
    }
    S.switch_after_chunk = 1;
    vxd_switch_timer(); vxd_switch_timer();
    vxd_switch_timer(); vxd_switch_timer();
    assert(S.hw_mode == SND2LPT_DEV_CM32L && S.word_cnt == 3);
    assert(S.words[0] == 0x91 && S.words[1] == 60 && S.words[2] == 100);

    for (mode = SND2LPT_DEV_MT32; mode <= SND2LPT_DEV_CM32L; ++mode) {
        assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
        for (i = 0; i < sizeof(sysex); i += 256) {
            unsigned size = sizeof(sysex) - i;
            assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, sysex + i, size < 256 ? size : 256,
                                  NULL, 0, NULL) == SND2LPT_OK);
        }
        vxd_switch_timer(); vxd_switch_timer();
        assert(S.hw_mode == mode && S.trapped[0x330] && S.trapped[0x331]);
        assert(S.word_cnt == (int)sizeof(sysex));
        for (i = 0; i < sizeof(sysex); ++i) assert(S.words[i] == sysex[i]);
        S.word_cnt = 0;
        vxd_io_dispatch(0x330, 1, 0x91);
        assert(S.word_cnt == 1 && S.words[0] == 0x91);
        assert(vxd_handle_api(SND2LPT_FN_MIDI_RESET, NULL, 0, NULL, 0, NULL) == SND2LPT_OK);
        assert(S.word_cnt == 3 && S.words[1] == 0x1FF && S.words[2] == 0x13F);
    }
    /* Auto-switch MIDI picks CM32L when Mode 7 is disabled. */
    {
        snd2lpt_config_t cfg = g_cfg;
        s2l_u8 note[3] = { 0x91, 60, 100 };
        cfg.active_mode = SND2LPT_DEV_OPL2;
        cfg.enabled_mask &= (s2l_u16)~(1u << SND2LPT_DEV_MIDI);
        cfg.flags |= SND2LPT_FLAG_AUTO_MIDI;
        assert(vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), NULL, 0, NULL) == SND2LPT_OK);
        vxd_switch_timer(); vxd_switch_timer();
        S.word_cnt = 0;
        assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, note, 3, NULL, 0, NULL) == SND2LPT_OK);
        vxd_switch_timer(); vxd_switch_timer();
        assert(S.hw_mode == SND2LPT_DEV_CM32L && S.word_cnt == 3);
    }
    printf("PASS Roland modes, queued bank M and MPU-401 reset\n");
}

static void test_auto_midi_queue_and_rp2040_words(void) {
    snd2lpt_config_t cfg;
    snd2lpt_status_t st;
    s2l_u8 msg[3] = { 0x90, 69, 120 };
    s2l_u8 mode;

    reset_sim(0x0400);
    cfg = g_cfg;
    cfg.active_mode = SND2LPT_DEV_OPL2;
    cfg.flags = SND2LPT_FLAG_AUTO_MIDI;
    assert(vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), &st, sizeof(st), NULL) == SND2LPT_OK);
    vxd_switch_timer();
    vxd_switch_timer();
    assert(S.hw_mode == SND2LPT_DEV_OPL2);

    /* MIDI write triggers auto-switch and queues bytes until switch finishes. */
    assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, msg, 3, NULL, 0, NULL) == SND2LPT_OK);
    assert(S.word_cnt == 0); /* Queued, not dropped or sent too early. */
    vxd_switch_timer();
    vxd_switch_timer();
    assert(S.hw_mode == SND2LPT_DEV_MIDI);
    assert(S.word_cnt == 3);
    assert(S.words[0] == 0x90 && S.words[1] == 69 && S.words[2] == 120);

    /* Verify OPL2 exact RP2040 captured words. */
    mode = SND2LPT_DEV_OPL2;
    vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL);
    vxd_switch_timer(); vxd_switch_timer();
    S.word_cnt = 0; /* Hardware clears FIFO after the PCVX clear pulse. */
    vxd_io_dispatch(0x388, 1, 0x20);
    vxd_io_dispatch(0x389, 1, 0x21);
    assert(S.word_cnt == 2 && S.words[0] == 0x020 && S.words[1] == 0x121);

    mode = SND2LPT_DEV_OPL3;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL) == SND2LPT_OK);
    vxd_switch_timer(); vxd_switch_timer();
    assert(S.hw_mode == mode && S.trapped[0x38B] && !S.trapped[0x38C]);
    S.word_cnt = 0;
    vxd_io_dispatch(0x38A, 1, 4);
    vxd_io_dispatch(0x38B, 1, 1);
    assert(S.word_cnt == 2 && S.words[0] == 0x204 && S.words[1] == 0x101);
    assert(vxd_io_dispatch(0x388, 0, 0) == 0);
    vxd_io_dispatch(0x388, 1, 4);
    vxd_io_dispatch(0x389, 1, 1);
    assert(vxd_io_dispatch(0x388, 0, 0) == 0xC0);

    /* Verify CMS exact RP2040 captured words (chip 0 + chip 1). */
    mode = SND2LPT_DEV_CMS;
    vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL);
    vxd_switch_timer(); vxd_switch_timer();
    S.word_cnt = 0;
    vxd_io_dispatch(0x221, 1, 0x1C);
    vxd_io_dispatch(0x220, 1, 0x02);
    vxd_io_dispatch(0x223, 1, 0x08);
    vxd_io_dispatch(0x222, 1, 200);
    assert(S.word_cnt == 4);
    assert(S.words[0] == 0x11C && S.words[1] == 0x002);
    assert(S.words[2] == 0x308 && S.words[3] == 0x2C8);

    /* Verify SID exact RP2040 captured words + ENT 0x200. */
    cfg = g_cfg;
    cfg.active_mode = SND2LPT_DEV_SID;
    cfg.flags |= SND2LPT_FLAG_SID_ENT;
    vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), &st, sizeof(st), NULL);
    vxd_switch_timer(); vxd_switch_timer();
    S.word_cnt = 0;
    assert(vxd_io_dispatch(0x200, 0, 0) == 0xA5);
    vxd_io_dispatch(0x280 + 0x18, 1, 0x0F);
    assert(S.word_cnt == 2 && S.words[0] == 0x018 && S.words[1] == 0x10F);

    /* Verify TND exact RP2040 captured words. */
    mode = SND2LPT_DEV_TND;
    vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL);
    vxd_switch_timer(); vxd_switch_timer();
    S.word_cnt = 0;
    vxd_io_dispatch(0x0C0, 1, 0x8E);
    assert(S.word_cnt == 1 && S.words[0] == 0x18E);

    /* Verify AY exact RP2040 captured words. */
    mode = SND2LPT_DEV_AY;
    vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, &st, sizeof(st), NULL);
    vxd_switch_timer(); vxd_switch_timer();
    S.word_cnt = 0;
    vxd_io_dispatch(0x220, 1, 0x07);
    vxd_io_dispatch(0x221, 1, 0x3E);
    assert(S.word_cnt == 2 && S.words[0] == 0x007 && S.words[1] == 0x13E);

    printf("PASS auto-MIDI queue & all 7 synth RP2040 wire words\n");
}

static s2l_u32 wave_ctrl(s2l_u8 cmd) {
    return vxd_handle_api(SND2LPT_FN_WAVE_CTRL, &cmd, 1, NULL, 0, NULL);
}

static s2l_u32 start_stereo_wave(void) {
    snd2lpt_wave_open_t wo = { 8192, 2, 8, 0 };
    snd2lpt_wave_write_t ww = { 4, 0, { 0x11, 0xEE, 0x22, 0xDD } };
    s2l_u32 rc;
    assert(vxd_handle_api(SND2LPT_FN_WAVE_OPEN, &wo, sizeof(wo), NULL, 0, NULL) == SND2LPT_OK);
    rc = wave_ctrl(SND2LPT_WCMD_START);
    if (rc == SND2LPT_OK) {
        assert(vxd_handle_api(SND2LPT_FN_WAVE_WRITE, &ww, 8, NULL, 0, NULL) == SND2LPT_OK);
    }
    return rc;
}

static void test_wave_irq8_and_dss_fallback(void) {
    snd2lpt_config_t cfg;
    snd2lpt_status_t st;

    reset_sim(0x0400);
    cfg = g_cfg;
    cfg.active_mode = SND2LPT_DEV_STEREO;
    cfg.wave_dac_mode = SND2LPT_WAVE_STEREO;
    vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), &st, sizeof(st), NULL);
    vxd_switch_timer(); vxd_switch_timer();
    S.stereo_l_cnt = 0; /* Discard silent park edge from PCVX clear -> idle. */
    S.stereo_r_cnt = 0;

    assert(start_stereo_wave() == SND2LPT_OK);
    assert(S.irq8_active == 1 && S.dss_timer_active == 0);
    vxd_rtc_tick();
    vxd_rtc_tick();
    assert(S.stereo_l_cnt == 2 && S.stereo_l[0] == 0x11 && S.stereo_l[1] == 0x22);
    assert(S.stereo_r_cnt == 2 && S.stereo_r[0] == 0xEE && S.stereo_r[1] == 0xDD);
    assert(wave_ctrl(SND2LPT_WCMD_PAUSE) == SND2LPT_OK);
    assert(S.irq8_active == 0 && !g_core.wave.playing);
    assert(wave_ctrl(SND2LPT_WCMD_RESTART) == SND2LPT_OK);
    assert(S.irq8_active == 1 && g_core.wave.playing);
    assert(wave_ctrl(SND2LPT_WCMD_CLOSE) == SND2LPT_OK);
    assert(S.irq8_active == 0 && !g_core.wave.ring);

    /* Simulate IRQ8 unavailable -> automatic fallback to DSS 7 kHz VTD timer. */
    S.irq8_fail = 1;
    assert(start_stereo_wave() == SND2LPT_OK);
    assert(S.dss_timer_active == 1);
    vxd_switch_timer(); vxd_switch_timer(); /* Finish fallback switch to DSS. */
    assert(wave_ctrl(SND2LPT_WCMD_PAUSE) == SND2LPT_OK);
    S.irq8_fail = 0;
    assert(wave_ctrl(SND2LPT_WCMD_RESTART) == SND2LPT_OK);
    assert(S.dss_timer_active && !S.irq8_active && g_core.wave.out_rate == SND2LPT_DSS_RATE);
    vxd_dss_timer();
    assert(S.hw_mode == SND2LPT_DEV_DSS && S.dss_cnt >= 1);
    assert(wave_ctrl(SND2LPT_WCMD_CLOSE) == SND2LPT_OK);

    /* IRQ8 becomes available before the board finishes the switch to stereo. */
    S.irq8_fail = 1;
    assert(start_stereo_wave() == SND2LPT_OK);
    assert(wave_ctrl(SND2LPT_WCMD_PAUSE) == SND2LPT_OK);
    S.irq8_fail = 0;
    assert(wave_ctrl(SND2LPT_WCMD_RESTART) == SND2LPT_OK);
    assert(S.irq8_active && g_core.wave.out_rate == SND2LPT_RTC_8192);
    vxd_rtc_tick();
    assert(g_core.switch_phase && snd2lpt_wave_buffered(&g_core.wave) == 4u);
    vxd_switch_timer(); vxd_switch_timer();
    vxd_rtc_tick();
    assert(S.hw_mode == SND2LPT_DEV_STEREO && snd2lpt_wave_buffered(&g_core.wave) == 2u);
    vxd_exit();
    assert(S.dss_timer_active == 0);

    /* A disabled DSS mode cannot serve as the IRQ8 fallback. */
    reset_sim(0x0400);
    S.irq8_fail = 1;
    cfg = g_cfg;
    cfg.active_mode = cfg.wave_dac_mode;
    cfg.enabled_mask &= (s2l_u16)~(1u << SND2LPT_DEV_DSS);
    assert(vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), NULL, 0, NULL) == SND2LPT_OK);
    vxd_switch_timer(); vxd_switch_timer();
    assert(start_stereo_wave() == SND2LPT_ERR_BUSY);
    assert(!g_core.wave.playing && !S.dss_timer_active && S.hw_mode == SND2LPT_DEV_STEREO);
    assert(wave_ctrl(SND2LPT_WCMD_CLOSE) == SND2LPT_OK);
    printf("PASS wave IRQ8 stereo & DSS fallback\n");
}

static void mpu_cmd(s2l_u8 cmd) {
    vxd_io_dispatch(0x331, 1, cmd);
    assert(vxd_io_dispatch(0x331, 0, 0) == 0);
    assert(vxd_io_dispatch(0x330, 0, 0) == 0xFE);
}

static void test_intelligent(s2l_u16 version, s2l_u8 mode, int busy) {
    reset_sim(version);
    S.vm = 0x2345;
    S.irq9_busy = busy;
    start_mode_switch(mode);
    vxd_switch_timer(); vxd_switch_timer();
    S.word_cnt = 0;
    vxd_io_dispatch(0x331, 1, 0xFF);
    assert(S.pending == !busy && S.irq9_active == !busy);
    assert(vxd_io_dispatch(0x331, 0, 0) == 0);
    assert(vxd_io_dispatch(0x330, 0, 0) == 0xFE && !S.pending);
    mpu_cmd(0xAC);
    assert(S.pending == !busy && S.irq9_active == !busy);
    assert(vxd_io_dispatch(0x330, 0, 0) == 0x15 && !S.pending);
    mpu_cmd(0xEC);
    vxd_io_dispatch(0x330, 1, 1);
    mpu_cmd(0xB8);
    S.now = 0xFFFFFFFCu;
    mpu_cmd(8);
    assert(mpu_timing && mpu_to == 12);
    S.now += 4;
    vxd_mpu_timer();
    assert(!S.pending && vxd_io_dispatch(0x331, 0, 0) == 0x80);
    ++S.now;
    vxd_mpu_timer();
    assert(S.pending == !busy);
    assert(vxd_io_dispatch(0x330, 0, 0) == 0xF0 && !S.pending);
    vxd_io_dispatch(0x330, 1, 3);
    vxd_io_dispatch(0x330, 1, 0x91);
    vxd_io_dispatch(0x330, 1, 60);
    vxd_io_dispatch(0x330, 1, 100);
    S.now += 14;
    vxd_mpu_timer();
    assert(S.word_cnt == 1 && S.words[0] == 0x1FF);
    ++S.now;
    vxd_mpu_timer();
    assert(S.word_cnt == 4 && S.words[1] == 0x91 && S.words[2] == 60 && S.words[3] == 100);
    assert(S.pending == !busy);
    vxd_mpu_vm_exit(0x9876);
    assert(mpu_timing);
    vxd_mpu_vm_exit(S.vm);
    assert(!mpu_timing && !mpu_to && !S.pending && !S.irq9_active);
    mpu_cmd(0x95);
    assert(mpu_timing);
    vxd_io_dispatch(0x331, 1, 0x3F);
    assert(!mpu_timing && !S.irq9_active);
    vxd_io_dispatch(0x330, 1, 0xF8);
    assert(vxd_io_dispatch(0x331, 0, 0) == 0);
    assert(vxd_io_dispatch(0x330, 0, 0) == 0xFE);
    assert(vxd_io_dispatch(0x331, 0, 0) == 0x80);
    assert(S.word_cnt > 0 && S.words[S.word_cnt - 1] == 0xF8);
    mpu_cmd(0xFF);
    mpu_cmd(0x95);
    start_mode_switch(SND2LPT_DEV_OPL2);
    assert(!mpu_timing && !mpu_to && !S.irq9_active);
    vxd_mpu_timer();
    vxd_exit();
    printf("PASS MPU-401 DOS VM version %04x mode %u, %s\n", version, mode, busy ? "polling" : "IRQ 9");
}

static void test_features(s2l_u16 version) {
    snd2lpt_status_t st;
    snd2lpt_config_t cfg;
    snd2lpt_wave_open_t wave = { 8192, 2, 8, 0 };
    s2l_u8 mode = SND2LPT_DEV_MIDI;
    s2l_u8 note[] = {0x91, 60, 100};
    reset_sim(version);
    S.features = S2L_FEATURES(0x1FFF, 0x1800);
    assert(vxd_handle_api(SND2LPT_FN_GET_STATUS, NULL, 0, &st, sizeof(st), NULL) == SND2LPT_OK);
    assert(st.supported_mask == 0x1800 && st.config.enabled_mask == 0x1FFF);
    assert(st.active_mode == SND2LPT_DEV_OFF);
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_ERR_DISABLED);
    assert(vxd_handle_api(SND2LPT_FN_WAVE_OPEN, &wave, sizeof(wave), NULL, 0, NULL) == SND2LPT_ERR_DISABLED);
    cfg = st.config;
    cfg.active_mode = SND2LPT_DEV_OPL3;
    cfg.flags = SND2LPT_FLAG_AUTO_MIDI | SND2LPT_FLAG_AUTO_WAVE;
    assert(vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), NULL, 0, NULL) == SND2LPT_OK);
    assert(g_cfg.active_mode == SND2LPT_DEV_OFF);
    assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, note, 3, NULL, 0, NULL) == SND2LPT_OK);
    vxd_switch_timer(); vxd_switch_timer();
    assert(S.hw_mode == SND2LPT_DEV_CM32L && S.word_cnt == 3);
    S.corrupt = 1;
    assert(vxd_handle_api(SND2LPT_FN_GET_STATUS, NULL, 0, &st, sizeof(st), NULL) == SND2LPT_OK);
    assert(!st.supported_mask && st.active_mode == SND2LPT_DEV_OFF);
    S.corrupt = 0;
    S.features = 0;
    assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, note, 3, NULL, 0, NULL) == SND2LPT_ERR_DISABLED);
    mode = SND2LPT_DEV_OFF;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
    S.features = S2L_FEATURES(0x02FF, 0x001F);
    mode = SND2LPT_DEV_OPL2;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
    vxd_switch_timer(); vxd_switch_timer();
    assert(S.hw_mode == mode && enabled_modes() == 0x001F);
    cfg.lpt_port = 0x278;
    assert(vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), &st, sizeof(st), NULL) == SND2LPT_OK);
    assert(!st.supported_mask && st.active_mode == SND2LPT_DEV_OFF);
    /* The pin test must still run with no board at the selected LPT address. */
    {
        snd2lpt_pins_t pins;
        s2l_u8 start = 1;
        int count = 0;
        assert(vxd_handle_api(SND2LPT_FN_PINS, &start, 1, &pins, sizeof(pins), NULL) == SND2LPT_OK);
        assert(pins.phase && vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_ERR_BUSY);
        do {
            vxd_switch_timer();
            assert(vxd_handle_api(SND2LPT_FN_PINS, NULL, 0, &pins, sizeof(pins), NULL) == SND2LPT_OK);
            assert(++count < 70);
        } while (pins.phase);
        assert(!pins.paths && !g_switch_to);
    }
    printf("PASS firmware masks, corrupt replies, port change and reconnect %04x\n", version);
}

static void test_live_selection(s2l_u16 version) {
    snd2lpt_wave_open_t wave = { 8192, 2, 8, 0 };
    s2l_u8 start = SND2LPT_WCMD_START, close = SND2LPT_WCMD_CLOSE;
    s2l_u8 target = SND2LPT_DEV_OPL3, note[] = {0x91, 60, 100};
    snd2lpt_config_t cfg;
    unsigned i;
    for (i = 0; i < 3; ++i) {
        reset_sim(version);
        S.features = S2L_FEATURES(0x1FFF, 0x07FF);
        cfg = g_cfg;
        cfg.flags = SND2LPT_FLAG_AUTO_MIDI;
        cfg.active_mode = cfg.wave_dac_mode;
        assert(vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), NULL, 0, NULL) == SND2LPT_OK);
        vxd_switch_timer(); vxd_switch_timer();
        assert(vxd_handle_api(SND2LPT_FN_WAVE_OPEN, &wave, sizeof(wave), NULL, 0, NULL) == SND2LPT_OK);
        assert(vxd_handle_api(SND2LPT_FN_WAVE_CTRL, &start, 1, NULL, 0, NULL) == SND2LPT_OK);
        assert(vxd_handle_api(SND2LPT_FN_MIDI_WRITE, note, sizeof(note), NULL, 0, NULL) == SND2LPT_ERR_BUSY);
        assert(g_core.wave.playing && S.irq8_active && !g_core.switch_phase);
        if (i != 0) S.features = 0;
        if (i == 2) {
            cfg.active_mode = target;
            assert(vxd_handle_api(SND2LPT_FN_SET_CONFIG, &cfg, sizeof(cfg), NULL, 0, NULL) == SND2LPT_OK);
        } else {
            assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &target, 1, NULL, 0, NULL) ==
                   (i ? SND2LPT_ERR_DISABLED : SND2LPT_OK));
        }
        assert(!g_core.wave.playing && !S.irq8_active);
        assert(g_cfg.active_mode == (i ? SND2LPT_DEV_OFF : target));
        assert(!i || !g_core.switch_phase);
        assert(vxd_handle_api(SND2LPT_FN_WAVE_CTRL, &close, 1, NULL, 0, NULL) == SND2LPT_OK);
        vxd_exit();
    }
    printf("PASS live mode selection %04x\n", version);
}

static void test_flash_access(void) {
    VoxPacket request = { VOXF_ENTER, 0, 0, {0} };
    VoxReply reply;
    snd2lpt_status_t st;
    s2l_u32 got, lines;
    s2l_u8 mode = SND2LPT_DEV_OPL2;
    reset_sim(0x040A);
    assert(vxd_handle_api(SND2LPT_FN_FLASH, &request, 1, &reply, sizeof(reply), NULL) == SND2LPT_ERR_BAD_SIZE);
    g_wave_open = 1;
    assert(vxd_handle_api(SND2LPT_FN_FLASH, &request, sizeof(request), &reply, sizeof(reply), NULL) == SND2LPT_ERR_BUSY);
    g_wave_open = 0;
    S.features = 0;
    assert(vxd_handle_api(SND2LPT_FN_FLASH, &request, sizeof(request), &reply, sizeof(reply), &got) == SND2LPT_OK);
    assert(got == sizeof(reply) && !S.trapped[0x330] && (S.lpt_lines & 255) == 0xED);
    lines = S.lpt_lines;
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_ERR_BUSY);
    assert(vxd_handle_api(SND2LPT_FN_GET_STATUS, NULL, 0, &st, sizeof(st), NULL) == SND2LPT_OK);
    assert(st.switching && st.active_mode == SND2LPT_DEV_OFF && !st.supported_mask && lines == S.lpt_lines);
    request.command = VOXF_END;
    assert(vxd_handle_api(SND2LPT_FN_FLASH, &request, sizeof(request), &reply, sizeof(reply), NULL) == SND2LPT_OK);
    request.command = VOXF_PAGE;
    assert(vxd_handle_api(SND2LPT_FN_FLASH, &request, sizeof(request), &reply, sizeof(reply), NULL) == SND2LPT_ERR_BAD_ARG);
    request.command = VOXF_ENTER;
    assert(vxd_handle_api(SND2LPT_FN_FLASH, &request, sizeof(request), &reply, sizeof(reply), NULL) == SND2LPT_OK);
    S.now += 15001u;
    S.features = S2L_FEATURES(0x1FFF, 0x1FFF);
    assert(vxd_handle_api(SND2LPT_FN_SET_MODE, &mode, 1, NULL, 0, NULL) == SND2LPT_OK);
    assert(!g_flashing);
    printf("PASS flash access, audio interlock, probe exclusion and timeout\n");
}

int main(void) {
    test_flash_access();
    test_live_selection(0x030A);
    test_live_selection(0x0400);
    test_features(0x030A);
    test_features(0x0400);
    test_intelligent(0x030A, SND2LPT_DEV_MT32, 0);
    test_intelligent(0x0400, SND2LPT_DEV_CM32L, 0);
    test_intelligent(0x040A, SND2LPT_DEV_MIDI, 1);
    test_roland();
    test_win9x_conflict_and_off();
    test_win31_no_remove();
    test_auto_midi_queue_and_rp2040_words();
    test_wave_irq8_and_dss_fallback();
    printf("ALL VXD STATE & RP2040 WIRE TESTS PASSED\n");
    return 0;
}
