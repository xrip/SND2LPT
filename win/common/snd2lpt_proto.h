/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
#ifndef SND2LPT_PROTO_H
#define SND2LPT_PROTO_H

/* Portable fixed-width types for Open Watcom 16/32-bit and GCC. */
#if defined(__WATCOMC__)
typedef unsigned char  s2l_u8;
typedef unsigned short s2l_u16;
typedef unsigned long  s2l_u32;
typedef signed short   s2l_i16;
typedef signed long    s2l_i32;
#else
#include <stdint.h>
typedef uint8_t  s2l_u8;
typedef uint16_t s2l_u16;
typedef uint32_t s2l_u32;
typedef int16_t  s2l_i16;
typedef int32_t  s2l_i32;
#endif

#define SND2LPT_PROTO_VER      2u
#define SND2LPT_VXD_ID         0x3E70u
#define SND2LPT_API_SIG        0x5332u /* 'S2' */

/* Device mode IDs matching firmware and dos/snd2lpt/data.inc. */
#define SND2LPT_DEV_COVOX      0u
#define SND2LPT_DEV_STEREO     1u
#define SND2LPT_DEV_FTL        2u
#define SND2LPT_DEV_DSS        3u
#define SND2LPT_DEV_OPL2       4u
#define SND2LPT_DEV_TND        5u
#define SND2LPT_DEV_CMS        6u
#define SND2LPT_DEV_MIDI       7u
#define SND2LPT_DEV_SID        8u
#define SND2LPT_DEV_AY         9u
#define SND2LPT_DEV_OPL3       10u
#define SND2LPT_DEV_MT32       11u
#define SND2LPT_DEV_CM32L      12u
#define SND2LPT_DEV_COUNT      13u
#define SND2LPT_DEV_OFF        0xFFu

/* Default base I/O ports and ranges. */
#define SND2LPT_DEFAULT_LPT    0x0378u
#define SND2LPT_DEFAULT_OPL2   0x0388u
#define SND2LPT_DEFAULT_TND    0x00C0u
#define SND2LPT_DEFAULT_CMS    0x0220u
#define SND2LPT_DEFAULT_MIDI   0x0330u
#define SND2LPT_DEFAULT_SID    0x0280u
#define SND2LPT_DEFAULT_AY     0x0220u
#define SND2LPT_SID_ENT_PORT   0x0200u

#define SND2LPT_PORTS_OPL2     2u
#define SND2LPT_PORTS_OPL3     4u
#define SND2LPT_PORTS_TND      1u
#define SND2LPT_PORTS_CMS      16u
#define SND2LPT_PORTS_MIDI     2u
#define SND2LPT_PORTS_SID      32u
#define SND2LPT_PORTS_AY       16u

#define SND2LPT_DEFAULT_MASK   ((1u << SND2LPT_DEV_COUNT) - 1u)
#define SND2LPT_MIDI_MASK      ((1u << SND2LPT_DEV_MIDI) | (1u << SND2LPT_DEV_MT32) | (1u << SND2LPT_DEV_CM32L))
#define SND2LPT_WAVE_MASK      ((1u << SND2LPT_DEV_COVOX) | (1u << SND2LPT_DEV_STEREO) | (1u << SND2LPT_DEV_DSS))

/* Wave DAC modes and RTC rates. */
#define SND2LPT_WAVE_COVOX     0u
#define SND2LPT_WAVE_STEREO    1u
#define SND2LPT_WAVE_DSS       3u
#define SND2LPT_RTC_8192       8192u
#define SND2LPT_RTC_16384      16384u
#define SND2LPT_DSS_RATE       7000u

/* Config flags. */
#define SND2LPT_FLAG_AUTO_MIDI 0x0001u
#define SND2LPT_FLAG_AUTO_WAVE 0x0002u
#define SND2LPT_FLAG_SID_ENT   0x0004u

/* Unified API function codes. Win32 DeviceIoControl uses (0x8000u | fn). */
#define SND2LPT_IOCTL_BASE     0x8000u
#define SND2LPT_FN_GET_STATUS  1u
#define SND2LPT_FN_SET_MODE    2u
#define SND2LPT_FN_SET_CONFIG  3u
#define SND2LPT_FN_MIDI_WRITE  4u
#define SND2LPT_FN_MIDI_RESET  5u
#define SND2LPT_FN_WAVE_OPEN   6u
#define SND2LPT_FN_WAVE_WRITE  7u
#define SND2LPT_FN_WAVE_CTRL   8u
#define SND2LPT_FN_WAVE_GETPOS 9u
#define SND2LPT_FN_PINS        10u
#define SND2LPT_FN_FLASH       11u

/* Wave control commands. */
#define SND2LPT_WCMD_START     0u
#define SND2LPT_WCMD_PAUSE     1u
#define SND2LPT_WCMD_RESTART   2u
#define SND2LPT_WCMD_RESET     3u
#define SND2LPT_WCMD_CLOSE     4u

/* Max payload sizes for flat IPC buffers. */
#define SND2LPT_MIDI_MAX_CHUNK 256u
#define SND2LPT_WAVE_MAX_CHUNK 2048u

/* API result codes. */
#define SND2LPT_OK             0u
#define SND2LPT_ERR_BAD_FN     1u
#define SND2LPT_ERR_BAD_SIZE   2u
#define SND2LPT_ERR_BAD_ARG    3u
#define SND2LPT_ERR_CONFLICT   4u
#define SND2LPT_ERR_DISABLED   5u
#define SND2LPT_ERR_BUSY       6u

#pragma pack(push, 1)

/* All low, all high, then one high and one low per DB25 input. */
typedef struct {
    s2l_u16 sample[26];
    s2l_u8 source[5]; /* DB25 source of ACK, BUSY, PE, SELECT and ERROR. Zero means no stable echo. */
    s2l_u8 paths;
    s2l_u8 phase;
    s2l_u8 attempt;
} snd2lpt_pins_t;

typedef struct snd2lpt_config_tag {
    s2l_u16 version;
    s2l_u16 size;
    s2l_u16 lpt_port;
    s2l_u8  active_mode;
    s2l_u8  wave_dac_mode;
    s2l_u16 enabled_mask;
    s2l_u16 port_opl2;
    s2l_u16 port_tnd;
    s2l_u16 port_cms;
    s2l_u16 port_midi;
    s2l_u16 port_sid;
    s2l_u16 port_ay;
    s2l_u16 wave_rtc_rate;
    s2l_u16 flags;
} snd2lpt_config_t;

typedef struct snd2lpt_status_tag {
    s2l_u16 version;
    s2l_u16 vmm_version;
    s2l_u8  active_mode;
    s2l_u8  hw_mode;
    s2l_u8  switching;
    s2l_u8  wave_active;
    s2l_u8  wave_using_dss;
    s2l_u8  reserved;
    s2l_u16 trapped_base;
    s2l_u16 trapped_count;
    s2l_u16 conflict_port;
    s2l_u32 wave_bytes_played;
    snd2lpt_config_t config;
    s2l_u16 supported_mask; /* Firmware capabilities never replace the saved preferences. */
} snd2lpt_status_t;

typedef struct snd2lpt_wave_open_tag {
    s2l_u32 sample_rate;
    s2l_u8  channels;
    s2l_u8  bits_per_sample;
    s2l_u16 reserved;
} snd2lpt_wave_open_t;

typedef struct snd2lpt_wave_write_tag {
    s2l_u16 length;
    s2l_u16 reserved;
    s2l_u8  data[SND2LPT_WAVE_MAX_CHUNK];
} snd2lpt_wave_write_t;

typedef struct snd2lpt_wave_pos_tag {
    s2l_u32 bytes_played;
    s2l_u32 ring_buffered;
} snd2lpt_wave_pos_t;

/* Win16 PM API parameter block passed in ES:BX. */
typedef struct snd2lpt_pm_req_tag {
    s2l_u16 sig;
    s2l_u16 fn;
    s2l_u16 in_off;
    s2l_u16 in_seg;
    s2l_u16 in_len;
    s2l_u16 out_off;
    s2l_u16 out_seg;
    s2l_u16 out_len;
    s2l_u16 bytes_ret;
    s2l_u16 status;
} snd2lpt_pm_req_t;

#pragma pack(pop)

#endif /* SND2LPT_PROTO_H */
