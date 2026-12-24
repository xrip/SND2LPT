/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * py32vox — Bare-metal LPT audio card emulator for PY32F003F18P6TU (48 MHz Cortex-M0+).
 * Emulates Covox, Stereo-On-1, FTL, Disney Sound Source, OPL2LPT, TNDLPT, and CMSLPT.
 */

#include <stdint.h>
#include "py32f003_regs.h"
#include "py32vox_config.h"
#include "py32vox_hal.h"
#include "py32vox_devices.h"

extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

void Reset_Handler(void);
void Default_Handler(void);
void EXTI0_1_IRQHandler(void);
void EXTI4_15_IRQHandler(void);
void TIM1_BRK_UP_TRG_COM_IRQHandler(void);
void TIM14_IRQHandler(void);

/* Cortex-M0+ vector table (16 core exceptions + 32 NVIC IRQs). */
__attribute__((section(".vectors"), used))
const void *const g_vectors[48] = {
    [0]         = &_estack,
    [1]         = Reset_Handler,
    [2 ... 20]  = Default_Handler,
    [21]        = EXTI0_1_IRQHandler,             /* IRQ 5  */
    [22]        = Default_Handler,                /* IRQ 6  */
    [23]        = EXTI4_15_IRQHandler,            /* IRQ 7  */
    [24 ... 28] = Default_Handler,
    [29]        = TIM1_BRK_UP_TRG_COM_IRQHandler, /* IRQ 13 */
    [30 ... 34] = Default_Handler,
    [35]        = TIM14_IRQHandler,               /* IRQ 19 */
    [36 ... 47] = Default_Handler
};

void Default_Handler(void) {
    for (;;) {
    }
}

#if PY32VOX_BENCH
static void bench_print_menu(void) {
    uart_puts("\r\n--- py32vox (");
    uart_put_u32(vox_sysclk_hz() / 1000000u);
    uart_puts(" MHz) active=");
    uart_puts(vox_device_name(vox_device_current()));
    uart_puts(" ---\r\n");
    uart_puts("0:Covox 1:Stereo 2:FTL 3:DSS 4:OPL2 5:Tandy 6:CMS 7:MIDI 8:SID 9:AY\r\n");
    uart_puts("B:Benchmark  H:HW self-test  L:LPT stress (disconnect LPT)  P:Demo tone  R:Reboot->ISP\r\n> ");
}

static uint8_t g_tilde_esc;

static void bench_poll_uart(void) {
    int32_t ch = uart_getc_nonblock();
    if (ch < 0) {
        return;
    }
    if (g_tilde_esc) {
        g_tilde_esc = 0u;
        if (ch == 'B' || ch == 'b') {
            uart_puts("\r\nREBOOT->BOOT\r\n");
            uart_flush_tx();
            vox_reboot_to_boot();
        }
        return;
    }
    if (ch == '~') {
        g_tilde_esc = 1u;
        return;
    }
    if (ch >= 'a' && ch <= 'z') {
        ch -= 32;
    }
    if (ch >= '0' && ch <= '9') {
        vox_dev_id_t dev = (vox_dev_id_t)(ch - '0');
        vox_device_select(dev);
        uart_puts("\r\nMODE -> ");
        uart_puts(vox_device_name(dev));
        uart_puts("\r\n> ");
    } else if (ch == 'B') {
        vox_bench_run_all();
        uart_puts("> ");
    } else if (ch == 'L') {
        vox_bench_lpt();
        uart_puts("> ");
    } else if (ch == 'H') {
        vox_bench_hw_test();
        uart_puts("> ");
    } else if (ch == 'P') {
        vox_bench_toggle_demo();
        uart_puts("> ");
    } else if (ch == 'R') {
        uart_puts("\r\nREBOOT->BOOT\r\n");
        uart_flush_tx();
        vox_reboot_to_boot();
    } else if (ch == '\r' || ch == '\n' || ch == '?') {
        bench_print_menu();
    }
}
#endif

int main(void) {
    vox_hal_init();
    vox_devices_init(PY32VOX_DEFAULT_DEV);

#if PY32VOX_BENCH
    uart_init();
    for (uint32_t i = 0u; i < 100u; ++i) {
        vox_delay_us(1000u); /* Wait 100 ms so host terminal switches to 8N1 after GO. */
    }
    bench_print_menu();
    vox_bench_run_all();
    uart_puts("> ");
#endif

    for (;;) {
        vox_device_poll();
#if PY32VOX_BENCH
        bench_poll_uart();
#endif
    }
}

void Reset_Handler(void) {
    /* Point VTOR at Main Flash so IRQs work after ROM bootloader GO command. */
    PY32_SCB_VTOR = 0x08000000u;

    uint32_t *src = &_sidata;
    for (uint32_t *dst = &_sdata; dst < &_edata; ++dst, ++src) {
        *dst = *src;
    }
    for (uint32_t *p = &_sbss; p < &_ebss; ++p) {
        *p = 0u;
    }
    main();
    for (;;) {
    }
}
