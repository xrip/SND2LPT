/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_CORE_H
#define SND2LPT_CORE_H

#include "snd2lpt_proto.h"
#include "../../common/mpu401.h"

#define SND2LPT_CTRL_SEND   0x0Eu
#define SND2LPT_CTRL_CLEAR  0x0Bu
#define SND2LPT_CTRL_IDLE   0x04u

#define SND2LPT_WAVE_RING_SIZE 16384u
#define SND2LPT_WAVE_RING_MASK (SND2LPT_WAVE_RING_SIZE - 1u)

typedef struct snd2lpt_io_ops_tag {
    void   (*outb)(void *ctx, s2l_u16 port, s2l_u8 val);
    s2l_u8 (*inb)(void *ctx, s2l_u16 port);
    void    *ctx;
} snd2lpt_io_ops_t;

typedef struct snd2lpt_wave_tag {
    s2l_u8  ring[SND2LPT_WAVE_RING_SIZE];
    s2l_u32 head;
    s2l_u32 tail;
    s2l_u32 sample_rate;
    s2l_u32 out_rate;
    s2l_u32 phase_step;
    s2l_u32 phase_acc;
    s2l_u32 bytes_played;
    s2l_u8  channels;
    s2l_u8  bits_per_sample;
    s2l_u8  frame_bytes;
    s2l_u8  playing;
    s2l_u8  cur_left;
    s2l_u8  cur_right;
    s2l_u8  has_sample;
} snd2lpt_wave_t;

typedef struct snd2lpt_core_tag {
    snd2lpt_io_ops_t io;
    s2l_u16 lpt_port;
    s2l_u8  hw_mode;
    s2l_u8  switch_phase;
    s2l_u8  switch_target;

    /* OPL2 and OPL3 share the primary timers. */
    s2l_u8 opl_addr;
    s2l_u8 opl_status;

    /* CMS state (Mode 6). */
    s2l_u8 cms_detect;

    mpu401_t mpu;
    s2l_u16 mpu_flags;

    /* SID state (Mode 8). */
    s2l_u8 sid_last_bus;
    s2l_u8 sid_v3_flo;
    s2l_u8 sid_v3_fhi;
    s2l_u8 sid_v3_ctrl;
    s2l_u8 sid_osc3;

    /* AY8930 / Sound Master state (Mode 9). */
    s2l_u8 ay_index;
    s2l_u8 ay_mode;
    s2l_u8 ay_regs[32];

    /* Wave PCM ring buffer and resampler (Modes 0, 1, 3). */
    snd2lpt_wave_t wave;
} snd2lpt_core_t;

void    snd2lpt_config_defaults(snd2lpt_config_t *cfg);
s2l_u16 snd2lpt_mode_port(const snd2lpt_config_t *cfg, s2l_u8 mode);
s2l_u16 snd2lpt_mode_port_count(s2l_u8 mode);

void    snd2lpt_core_init(snd2lpt_core_t *c, const snd2lpt_io_ops_t *io, s2l_u16 lpt_port);
void    snd2lpt_core_reset_chips(snd2lpt_core_t *c);

/* PCVX mode-switch encoder and non-blocking 3-phase sender. */
s2l_u8  snd2lpt_pcvx_byte(s2l_u8 dev_id);
void    snd2lpt_switch_begin(snd2lpt_core_t *c, s2l_u8 dev_id);
int     snd2lpt_switch_step(snd2lpt_core_t *c); /* Returns 1 while more timer steps remain. */
void    snd2lpt_park_ctrl(snd2lpt_core_t *c, s2l_u8 dev_id);
s2l_u16 snd2lpt_pin_step(snd2lpt_core_t *c, snd2lpt_pins_t *test);

/* Sound-chip I/O dispatchers matching dos/snd2lpt/drv_*.inc. */
s2l_u8  snd2lpt_io_opl2(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val);
s2l_u8  snd2lpt_io_tnd(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val);
s2l_u8  snd2lpt_io_cms(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val);
s2l_u8  snd2lpt_io_midi(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val);
s2l_u8  snd2lpt_io_sid(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val);
s2l_u8  snd2lpt_io_sid_ent(int is_out, s2l_u8 val);
s2l_u8  snd2lpt_io_ay(snd2lpt_core_t *c, s2l_u16 off, int is_out, s2l_u8 val);
s2l_u8  snd2lpt_io_dispatch(snd2lpt_core_t *c, s2l_u8 mode, s2l_u16 off, int is_out, s2l_u8 val);

/* Direct MIDI output helpers for S2P. */
void    snd2lpt_midi_send_raw_byte(snd2lpt_core_t *c, s2l_u8 byte, int is_cmd);
void    snd2lpt_midi_send_bytes(snd2lpt_core_t *c, const s2l_u8 *buf, s2l_u16 len);
s2l_u8  snd2lpt_midi_short_len(s2l_u8 status);
void    snd2lpt_midi_reset(snd2lpt_core_t *c);

/* Wave PCM ring buffer, integer resampler, and DAC output. */
void    snd2lpt_wave_set_out_rate(snd2lpt_wave_t *w, s2l_u32 out_rate);
void    snd2lpt_wave_open(snd2lpt_wave_t *w, s2l_u32 sample_rate, s2l_u8 channels,
                          s2l_u8 bits_per_sample, s2l_u32 out_rate);
void    snd2lpt_wave_reset(snd2lpt_wave_t *w);
s2l_u32 snd2lpt_wave_buffered(const snd2lpt_wave_t *w);
s2l_u32 snd2lpt_wave_write(snd2lpt_wave_t *w, const s2l_u8 *data, s2l_u32 len);
int     snd2lpt_wave_next_frame(snd2lpt_wave_t *w, s2l_u8 *out_l, s2l_u8 *out_r);
void    snd2lpt_wave_tick_covox(snd2lpt_core_t *c);
void    snd2lpt_wave_tick_stereo(snd2lpt_core_t *c);
void    snd2lpt_wave_tick_dss(snd2lpt_core_t *c);

/* Freestanding memory helpers so the VxD needs no C runtime. */
void    s2l_memset(void *dst, s2l_u8 val, s2l_u32 len);
void    s2l_memcpy(void *dst, const void *src, s2l_u32 len);

#endif /* SND2LPT_CORE_H */
