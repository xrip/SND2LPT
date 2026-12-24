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

int main(void) {
    vox_hal_init();
    vox_devices_init(PY32VOX_DEFAULT_DEV);

    for (;;) {
        vox_device_poll();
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
