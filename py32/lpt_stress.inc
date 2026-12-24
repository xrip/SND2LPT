/* Only run on a detached board. TIM16 drives D6, TIM14 drives the address flag.
 * TIM17 compare requests set EXTI pending bits through DMA independently of the CPU.
 * No UART output occurs during the timed window. */
#define STRESS_TIM16 ((py32_tim_t *)0x40014400u)
#define STRESS_TIM17 ((py32_tim_t *)0x40014800u)
#define DMA_REG(addr) (*(volatile uint32_t *)(addr))
#define DMA_CCR   DMA_REG(0x40020008u)
#define DMA_COUNT DMA_REG(0x4002000Cu)
#define DMA_PORT  DMA_REG(0x40020010u)
#define DMA_MEM   DMA_REG(0x40020014u)
#define DMA_MAP   DMA_REG(0x4001001Cu)

static void stress_pwm(py32_tim_t *timer, uint32_t period, uint32_t inverted) {
    timer->CR1 = 0;
    timer->PSC = 0;
    timer->ARR = period * 2u - 1u;
    timer->CCR1 = period;
    timer->CCMR1 = (inverted ? 6u : 7u) << 4;
    timer->CCER = 1;
    timer->EGR = 1;
}

static void stress_field(uint32_t n) {
    uart_putc(' ');
    uart_put_u32(n);
}

static void stress_load(vox_dev_id_t dev, unsigned profile) {
    switch (dev) {
    case VOX_DEV_OPL2:
        setup_opl2_channels(9);
        break;
    case VOX_DEV_TANDY:
        setup_tandy();
        break;
    case VOX_DEV_CMS:
        setup_cms();
        break;
    case VOX_DEV_MIDI:
        setup_midi(24, 32);
        midi_synth_write_byte(&g_synth.midi, 0x90u);
        break;
    case VOX_DEV_SID:
        setup_sid(1);
        break;
    case VOX_DEV_AY:
        for (unsigned chip = 0; chip < (profile == 1 ? 1u : 2u); ++chip) {
            ay_synth_write(&g_synth.ay, chip, 0, 13);
            ay_synth_write(&g_synth.ay, chip, 1, profile == 3 ? 0x0A : 0xA0);
            for (unsigned ch = 0; ch < 3; ++ch) {
                ay_synth_write(&g_synth.ay, chip, 0, 2 * ch);
                ay_synth_write(&g_synth.ay, chip, 1, profile == 3 ? 112 : 2);
                ay_synth_write(&g_synth.ay, chip, 0, 8 + ch);
                ay_synth_write(&g_synth.ay, chip, 1, 24);
            }
        }
        break;
    default:
        break;
    }
}

static void stress_run(vox_dev_id_t dev, unsigned profile, uint32_t rate, uint32_t count) {
    static const uint8_t data[] = {12,12,12,12,0xA8,0x9C,12,28,14,14};
    uint32_t period = (vox_sysclk_hz() + rate / 2) / rate;
    uint32_t flag = dev == VOX_DEV_STEREO ? 1u :
                    dev == VOX_DEV_FTL || dev == VOX_DEV_DSS || dev >= VOX_DEV_SID ? 128u :
                    dev == VOX_DEV_COVOX ? 0u : 4096u;
    volatile uint32_t flags[2];
    flags[0] = flag;
    flags[1] = dev == VOX_DEV_STEREO ? 2u : flag;
    uint32_t expected = data[dev];
    uint32_t address = dev == VOX_DEV_OPL2 || dev == VOX_DEV_CMS || dev >= VOX_DEV_SID;
    uart_flush_tx();
    vox_device_select(dev);
    PY32_TIM1->DIER = 0;
    stress_load(dev, profile);

    uint32_t am = PY32_GPIOA->MODER, af = PY32_GPIOA->AFRL, ap = PY32_GPIOA->PUPDR;
    uint32_t fm = PY32_GPIOF->MODER, ff = PY32_GPIOF->AFRL, fp = PY32_GPIOF->PUPDR;
    uint32_t bp = PY32_GPIOB->PUPDR;
    /* PA3 stays on the UART. PA2 goes low only for OPL register 0xA8. */
    if (dev == VOX_DEV_OPL2) {
        PY32_GPIOA->BSRR = 1u << 18;
        PY32_GPIOA->MODER = (am & ~(3u << 4)) | (1u << 4);
    }
    for (unsigned bit = 0; bit < 8; bit++) {
        if (bit != 3 && bit != 6) hw_set_pupd(PY32_GPIOA, bit, (expected >> bit) & 1u ? 1 : 2);
    }
    hw_set_pupd(PY32_GPIOB, 7, dev == VOX_DEV_CMS ? 2 : 1);
    hw_set_pupd(PY32_GPIOF, 0, dev == VOX_DEV_MIDI ? 2 : 1);
    stress_pwm(STRESS_TIM16, period, 0);
    /* Profile 2 alternates OPL pitch bytes or MIDI notes over four events.
     * Divide the timer clock by two so the slowest period fits 16 bits. */
    unsigned varying = profile == 2 && (dev == VOX_DEV_OPL2 || dev == VOX_DEV_MIDI);
    if (varying) {
        STRESS_TIM16->PSC = 1;
        STRESS_TIM16->CCR1 = (dev == VOX_DEV_OPL2 ? 3u : 1u) * period / 2u;
        STRESS_TIM16->EGR = 1;
    }
    STRESS_TIM16->BDTR = 1u << 15;
    hw_set_af_only(PY32_GPIOA, 6, 5);
    PY32_GPIOA->MODER = (PY32_GPIOA->MODER & ~(3u << 12)) | (2u << 12);
    if (address) {
        stress_pwm(PY32_TIM14, period, dev == VOX_DEV_CMS);
        hw_set_af_only(PY32_GPIOF, 0, 2);
        PY32_GPIOF->MODER = (fm & ~3u) | 2u;
    }

    /* A compare after DMA exhaustion can leave a pending request for the next run. */
    PY32_RCC->APBRSTR2 |= 1u << 18;
    PY32_RCC->APBRSTR2 &= ~(1u << 18);
    PY32_RCC->AHBRSTR |= 1u;
    PY32_RCC->AHBRSTR &= ~1u;
    STRESS_TIM17->ARR = period - 1u;
    STRESS_TIM17->CCR1 = period / 2u;
    STRESS_TIM17->EGR = 1;
    STRESS_TIM17->SR = 0;
    DMA_CCR = 0;
    DMA_REG(0x40020004u) = 15;
    DMA_MAP = (DMA_MAP & ~31u) | 26u;
    DMA_PORT = (uint32_t)&PY32_EXTI->SWIER;
    DMA_MEM = (uint32_t)flags;
    if (count && dev == VOX_DEV_STEREO) {
        DMA_COUNT = 2;
        DMA_CCR = 0xAB1u; /* Alternate EXTI0 and EXTI1. */
    } else if (count && flag) {
        DMA_COUNT = count;
        DMA_CCR = 0xA11u; /* Stop after exactly count requests. */
    }

    for (unsigned i = 0; i < 10; ++i) vox_device_poll();
    uint32_t errors = g_audio_underruns, lost = g_cmd_dropped;
    g_stress_ack = 0;
    g_stress_edges = g_stress_bad = g_stress_words = g_stress_full = 0;
    g_stress_expected[0] = expected | (dev == VOX_DEV_CMS ? 256u : 0u);
    g_stress_expected[1] = expected | 64u | ((address && dev != VOX_DEV_CMS) ? 256u : 0u);
    g_stress_expected[2] = g_stress_expected[0];
    g_stress_expected[3] = g_stress_expected[1];
    if (varying && dev == VOX_DEV_OPL2) g_stress_expected[1] &= ~64u;
    if (varying && dev == VOX_DEV_MIDI) g_stress_expected[2] |= 64u;
    g_hwtest_tim1_ticks = 0;
    PY32_TIM1->SR = 0;
    PY32_TIM1->DIER = 1;
    uint32_t start = PY32_SYST_CVR;
    if (count && address) PY32_TIM14->CR1 = 1;
    if (count) STRESS_TIM16->CR1 = 1;
    if (count) {
        STRESS_TIM17->DIER = 1u << 9;
        STRESS_TIM17->CR1 = 1;
    }
    uint32_t duration = count ? count * period : vox_sysclk_hz() / 5u;
    while (((start - PY32_SYST_CVR) & 0xFFFFFFu) < duration) vox_device_poll();
    STRESS_TIM17->CR1 = 0;
    STRESS_TIM17->DIER = 0;
    uint32_t elapsed = (start - PY32_SYST_CVR) & 0xFFFFFFu;
    uint32_t cnt = STRESS_TIM17->CNT;
    uint32_t sent = count ? (elapsed - cnt + period/2) / period + (cnt >= period/2) : 0;
    if (count && flag && dev != VOX_DEV_STEREO) {
        sent = count - DMA_COUNT;
    }
    uint32_t ticks = g_hwtest_tim1_ticks;
    DMA_CCR = 0;
    STRESS_TIM16->CR1 = 0;
    vox_exti_disable_all();
    if (address) {
        PY32_TIM14->CR1 = 0;
        PY32_TIM14->CCER = 0;
        PY32_TIM14->ARR = 65535;
        PY32_TIM14->EGR = 1;
        PY32_TIM14->CR1 = 1;
    }
    PY32_GPIOA->PUPDR = ap;
    PY32_GPIOA->AFRL = af;
    PY32_GPIOA->MODER = am;
    PY32_GPIOF->PUPDR = fp;
    PY32_GPIOF->AFRL = ff;
    PY32_GPIOF->MODER = fm;
    PY32_GPIOB->PUPDR = bp;
    /* Let queued bytes and any depleted audio buffer recover after a burst. */
    for (unsigned i = 0; i < 40; ++i) vox_device_poll();
    PY32_TIM1->DIER = 0;
    vox_delay_us(20u);
    uart_puts("\r\nL");
    stress_field(dev); stress_field(profile); stress_field(period); stress_field(count);
    stress_field(sent); stress_field(g_stress_edges); stress_field(g_stress_words);
    stress_field(g_cmd_dropped - lost); stress_field(g_stress_bad);
    stress_field(g_audio_underruns - errors); stress_field(ticks);
    stress_field(g_stress_full); stress_field(g_stress_ack);
}

void vox_bench_lpt(void) {
    vox_dev_id_t saved = g_active_dev;
    g_demo_on = 0;
    PY32_RCC->APBENR2 |= (3u << 17) | 1u;
    PY32_RCC->AHBENR |= 1;
    uart_puts("\r\nL mode profile period requested sent edges words dropped mismatch underrun ticks DSSfull ack");
    static const uint32_t rates[] = {2000, 3125, 5000, 7000, 10000, 15000, 20000, 30000, 40000, 50000, 75000, 100000};
    static const struct {
        vox_dev_id_t device;
        uint8_t profile;
    } cases[] = {
        {VOX_DEV_COVOX, 1}, {VOX_DEV_STEREO, 1}, {VOX_DEV_FTL, 1}, {VOX_DEV_DSS, 1},
        {VOX_DEV_OPL2, 1}, {VOX_DEV_TANDY, 1}, {VOX_DEV_CMS, 1}, {VOX_DEV_MIDI, 1},
        {VOX_DEV_SID, 1}, {VOX_DEV_AY, 1}, {VOX_DEV_AY, 2}, {VOX_DEV_AY, 3},
        {VOX_DEV_OPL2, 2}, {VOX_DEV_MIDI, 2}
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        vox_dev_id_t dev = cases[i].device;
        unsigned profile = cases[i].profile;
        stress_run(dev, profile, 10000, 0);
        for (unsigned k = 0; k < sizeof(rates)/sizeof(*rates); ++k) {
            unsigned rate = rates[k];
            if (dev == VOX_DEV_TANDY && rate > 50000) break;
            if (dev == VOX_DEV_DSS && rate > 10000) break;
            stress_run(dev, profile, rate, rate / 5);
        }
        stress_run(dev, profile, dev == VOX_DEV_TANDY ? 50000 : 100000, 128);
    }
    uart_puts("\r\nL complete\r\n");
    vox_device_select(saved);
}
