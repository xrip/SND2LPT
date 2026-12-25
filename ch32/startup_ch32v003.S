/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* Minimal RV32EC startup and PFIC address vector table for CH32V003F4P6. */

    .section .vectors, "ax", @progbits
    .align 2
    .global _vector_base
_vector_base:
    .option push
    .option norvc
    j       _start
    .option pop
    .word   0                       /* 1:  Reserved       */
    .word   Default_Handler         /* 2:  NMI            */
    .word   Default_Handler         /* 3:  HardFault      */
    .word   0                       /* 4:  Reserved       */
    .word   0                       /* 5:  Reserved       */
    .word   0                       /* 6:  Reserved       */
    .word   0                       /* 7:  Reserved       */
    .word   0                       /* 8:  Reserved       */
    .word   0                       /* 9:  Reserved       */
    .word   0                       /* 10: Reserved       */
    .word   0                       /* 11: Reserved       */
    .word   Default_Handler         /* 12: SysTick        */
    .word   0                       /* 13: Reserved       */
    .word   Default_Handler         /* 14: SW             */
    .word   0                       /* 15: Reserved       */
    .word   Default_Handler         /* 16: WWDG           */
    .word   Default_Handler         /* 17: PVD            */
    .word   Default_Handler         /* 18: FLASH          */
    .word   Default_Handler         /* 19: RCC            */
    .word   EXTI7_0_IRQHandler      /* 20: EXTI7_0        */
    .word   Default_Handler         /* 21: AWU            */
    .word   Default_Handler         /* 22: DMA1_CH1       */
    .word   Default_Handler         /* 23: DMA1_CH2       */
    .word   Default_Handler         /* 24: DMA1_CH3       */
    .word   Default_Handler         /* 25: DMA1_CH4       */
    .word   Default_Handler         /* 26: DMA1_CH5       */
    .word   Default_Handler         /* 27: DMA1_CH6       */
    .word   Default_Handler         /* 28: DMA1_CH7       */
    .word   Default_Handler         /* 29: ADC            */
    .word   Default_Handler         /* 30: I2C1_EV        */
    .word   Default_Handler         /* 31: I2C1_ER        */
    .word   Default_Handler         /* 32: USART1         */
    .word   Default_Handler         /* 33: SPI1           */
    .word   Default_Handler         /* 34: TIM1_BRK       */
    .word   TIM1_UP_IRQHandler      /* 35: TIM1_UP        */
    .word   Default_Handler         /* 36: TIM1_TRG_COM   */
    .word   Default_Handler         /* 37: TIM1_CC        */
    .word   TIM2_IRQHandler         /* 38: TIM2           */

    .section .init, "ax", @progbits
    .align 2
    .global _start
    .type _start, @function
_start:
    .option push
    .option norelax
    la      gp, __global_pointer$
    .option pop
    la      sp, _estack

    /* Disable HPE and nesting so standard GCC interrupt attributes work safely. */
    csrw    0x804, zero

    /* Mode 3: vectored address table starting at _vector_base. */
    la      t0, _vector_base
    ori     t0, t0, 3
    csrw    mtvec, t0

    /* Copy .data from Flash to SRAM. */
    la      a0, _sidata
    la      a1, _sdata
    la      a2, _edata
    bgeu    a1, a2, 2f
1:
    lw      t0, 0(a0)
    sw      t0, 0(a1)
    addi    a0, a0, 4
    addi    a1, a1, 4
    bltu    a1, a2, 1b
2:
    /* Clear .bss. */
    la      a0, _sbss
    la      a1, _ebss
    bgeu    a0, a1, 4f
3:
    sw      zero, 0(a0)
    addi    a0, a0, 4
    bltu    a0, a1, 3b
4:
    /* Enable machine-mode interrupts (MSTATUS.MIE | MPP=M) and enter main via mret. */
    li      t0, 0x1880
    csrw    mstatus, t0
    la      t0, main
    csrw    mepc, t0
    mret

    .align 2
    .global Default_Handler
    .type Default_Handler, @function
Default_Handler:
    j       Default_Handler
