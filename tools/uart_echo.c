/* UART test in SRAM. Call the echo implementation in the verified flash image.
 * Disconnect DB25. Only the weak pulls stimulate the LPT input pins.
 */
#include "py32vox_hal.c"

#define REG32(a) (*(volatile uint32_t *)(a))
#define CALL(addr) ((void (*)(void))((addr) | 1u))()
#define CALL_LEVELS() ((uint32_t(*)(void))(RELEASE_LEVELS | 1u))()
#define N 24
static volatile uint16_t ack[N], busy[N], observed[N];
static volatile unsigned frame, tick;
static unsigned d3;

static void pulls(uint32_t levels) {
    uint32_t a = 0;
    for (unsigned i = 0; i < 8; ++i) {
        if (i != 3) {
            a |= ((levels >> i) & 1u ? 1u : 2u) << (2 * i);
        }
    }
    PY32_GPIOA->PUPDR = (PY32_GPIOA->PUPDR & ~0x0300ffffu) | a | (levels & 1024 ? 1u : 2u) << 24;
    PY32_GPIOF->PUPDR =
        (PY32_GPIOF->PUPDR & ~15u) | (levels & 256 ? 1u : 2u) | (levels & 512 ? 4u : 8u);
    PY32_GPIOB->PUPDR = (PY32_GPIOB->PUPDR & ~(3u << 14)) | (levels & 2048 ? 1u : 2u) << 14;
}

static unsigned pattern(unsigned i) {
    unsigned mask = (1u << (i / 2)) ^ (i & 1 ? 4095u : 0u);
    return (mask & ~8u) | d3;
}

/* TIM3 supplies a 100 us time base. Keep the input stable for 12 ms,
 * then use D6 as the read clock and sample the actual ACK and BUSY pads. */
static void drive(void) {
    PY32_TIM3->SR = 0;
    unsigned i = frame, t = tick++;
    if (i >= N) {
        return;
    }
    if (!t) {
        pulls(pattern(i));
    }
    if (t == 120) {
        observed[i] = CALL_LEVELS();
    }
    if (t > 120) {
        unsigned pads = PY32_GPIOA->IDR;
        ack[i] = (ack[i] >> 1) | ((pads & (1u << 13)) << 2);
        busy[i] = (busy[i] >> 1) | ((pads & (1u << 14)) << 1);
    }
    if (t >= 120 && t < 136) {
        PY32_GPIOA->PUPDR ^= 3u << 12;
    }
    if (t == 136) {
        tick = 0;
        frame = i + 1;
        if (frame == N) {
            PY32_TIM3->DIER = 0;
        }
    }
}

__attribute__((naked)) void start(void) {
    __asm volatile("cpsid i\n ldr r0, =0x20002000\n msr msp,r0\n b run");
}
__attribute__((section(".vectors"), used))
const void *const vectors[48] = {[0] = (void *)0x20002000, [1] = start, [32] = drive};

static void hex(unsigned x) {
    for (int n = 12; n >= 0; n -= 4)
        uart_putc("0123456789ABCDEF"[(x >> n) & 15]);
    uart_putc(' ');
}

/* Discharge one input through its own pull while its neighbor floats.
 * Reverse the polarity and direction to distinguish coupling from leakage. */
static unsigned follows(unsigned source, unsigned victim) {
    unsigned hits = 0;
    for (unsigned i = 0; i < 16; i++) {
        unsigned high = i & 1;
        pulls(high ? 0 : 255);
        vox_delay_us(50);
        uint32_t p = PY32_GPIOA->PUPDR;
        p &= ~((3u << (2 * victim)) | (3u << (2 * source)));
        PY32_GPIOA->PUPDR = p | ((high ? 1u : 2u) << (2 * source));
        vox_delay_us(20);
        hits += ((PY32_GPIOA->IDR >> victim) & 1u) == high;
    }
    return hits;
}

static void test(unsigned cmd) {
    uart_puts("GO\r\n");
    uart_flush_tx();
    for (unsigned i = 0; i < 100; i++)
        vox_delay_us(1000);
    PY32_USART1->CR1 = 0;
    PY32_GPIOA->MODER &= ~0xf0u;
    d3 = cmd == 'L' ? 0 : 8;
    frame = tick = 0;
    for (unsigned i = 0; i < N; i++) {
        ack[i] = busy[i] = observed[i] = 0;
    }
    unsigned forward = follows(0, 7), reverse = follows(7, 0);
    pulls(0x5eb);
    vox_delay_us(100);
    unsigned entry = CALL_LEVELS();
    PY32_TIM3->CR1 = 0;
    PY32_TIM3->PSC = g_sysclk_mhz - 1;
    PY32_TIM3->ARR = 99;
    PY32_TIM3->EGR = 1;
    PY32_TIM3->SR = 0;
    PY32_NVIC_ICPR = 1u << 16;
    PY32_TIM3->DIER = 1;
    PY32_TIM3->CR1 = 1;
    __asm volatile("cpsie i");
    if (cmd == 'E' && entry == 0x5eb) {
        CALL(RELEASE_POLL);
    } else {
        ((void (*)(uint32_t))(RELEASE_ECHO | 1u))(600u);
    }
    __asm volatile("cpsid i");
    PY32_TIM3->DIER = 0;
    pulls(0);
    vox_delay_us(100);
    CALL(RELEASE_POLL);
    uart_init();
    uart_puts("\r\nECHO ");
    hex(entry);
    hex(frame);
    hex(forward);
    hex(reverse);
    hex(g_sysclk_mhz);
    uart_puts("\r\n");
    for (unsigned i = 0; i < frame; i++) {
        hex(pattern(i));
        hex(observed[i]);
        hex(ack[i]);
        hex(busy[i]);
        uart_puts("\r\n");
    }
    uart_puts("END\r\n");
}

void run(void) {
    REG32(0xe000e180) = 0xffffffffu;
    PY32_SCB_VTOR = (uint32_t)vectors;
    PY32_SYST_CSR = 0;
    for (volatile unsigned *p = (void *)0x20001400; p < (unsigned *)0x20001d00; p++)
        *p = 0;
    CALL(RELEASE_HAL);
    g_sysclk_mhz = *(volatile uint8_t *)RELEASE_MHZ;
    REG32(0xe000e180) = 0xffffffffu;
    PY32_NVIC_ISER = 1u << 16;
    uart_init();
    for (;;) {
        int ch = uart_getc_nonblock();
        if (ch == 'E' || ch == 'L')
            test(ch);
        if (ch == '?')
            uart_puts("PY32 ECHO SRAM\r\n");
        if (ch == 'R')
            vox_reboot_to_boot();
    }
}
