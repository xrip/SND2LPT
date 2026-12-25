/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* RP2040 firmware in rp2040js, with the LPT connector on one side and decoded I2S on the other. */
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { Simulator, ConsoleLogger, LogLevel } from 'rp2040js';

export const PIN = { DIR: 0, D0: 1, SELIN: 12, ERROR: 13, ACK: 14, BUSY: 15, PE: 16, SELECT: 17, BUTTON: 18, UNMUTE: 29 };
const FIFO_SIZE = 256;

export class Board {
    constructor(bootromPath, buildDir) {
        const nm = execFileSync('arm-none-eabi-nm', [buildDir + '/RP2040.elf'], { encoding: 'utf8', maxBuffer: 1 << 26 });
        this.symbols = Object.fromEntries(nm.split(/\r?\n/).map((line) => line.split(' ')).filter((f) => f.length === 3)
            .map(([address, , name]) => [name, parseInt(address, 16)]));
        this.bootrom = new Uint32Array(new Uint8Array(readFileSync(bootromPath)).buffer);

        this.ns = 0;
        this.ioNs = 1000; /* Time of one PC port access. */
        this.inputs = 1 << PIN.BUTTON;
        this.frames = [];
        this.shift = this.bclk = this.lrclk = this.left = 0;
        this.minFill = Infinity;
        this.start(readFileSync(buildDir + '/RP2040.bin'));
    }

    start(flash) {
        const { clock, rp2040 } = new Simulator();
        this.clock = clock;
        this.mcu = rp2040;
        this.mcu.logger = new ConsoleLogger(LogLevel.Error, false);
        this.mcu.loadBootrom(this.bootrom);
        this.mcu.flash.set(flash);
        this.mcu.core.PC = 0x10000000;
        /* The emulator steps PIO from timers. Step it here to keep the real clock ratios. */
        for (const pio of this.mcu.pio) { pio.run = () => {}; }
        Object.defineProperty(this.mcu, 'gpioValues', { get: () => this.inputs });
        this.mcu.peripherals[0x40058].onWatchdogTrigger = () => { this.restart = true; };
        this.romErase = this.romFunction('RE');
        this.romProgram = this.romFunction('RP');
        this.restart = false;
        this.cycle = 0;
        this.fifoSeen = 0;
        this.run(20e6); /* Boot time */
    }

    romFunction(code) {
        const wanted = code.charCodeAt(0) | code.charCodeAt(1) << 8;
        let entry = this.mcu.readUint16(0x14);
        while (this.mcu.readUint16(entry) !== wanted) { entry += 4; }
        return this.mcu.readUint16(entry + 2) & ~1;
    }

    /* The emulator has no flash writes. Do the work of the two boot ROM functions here. */
    emulateFlashRom() {
        const { core, flash, sram } = this.mcu;
        const [offset, second, third] = core.registers;
        if (core.PC === this.romErase) {
            flash.fill(0xFF, offset, offset + second);
        } else if (core.PC === this.romProgram) {
            const source = second - 0x20000000;
            for (let i = 0; i < third; ++i) { flash[offset + i] &= sram[source + i]; }
        } else {
            return;
        }
        core.PC = core.LR & ~1;
    }

    get mode() { return this.mcu.readUint8(this.symbols.g_active_dev); }
    word(name) { return this.mcu.readUint32(this.symbols[name]); }
    pin(n) { return this.mcu.gpio[n].outputValue ? 1 : 0; }

    decodeI2s() {
        const pins = this.mcu.pio[0].pinValues;
        const bclk = (pins >> 27) & 1;
        if (bclk && !this.bclk) {
            const lrclk = (pins >> 28) & 1;
            this.shift = ((this.shift << 1) | ((pins >> 26) & 1)) & 0xFFFF;
            if (lrclk !== this.lrclk) {
                const sample = (this.shift << 16) >> 16;
                if (lrclk) { this.left = sample; } else { this.frames.push([this.left, sample]); }
                this.lrclk = lrclk;
            }
        }
        this.bclk = bclk;
    }

    run(ns) {
        const end = this.ns + ns;
        while (this.ns < end) {
            if (this.restart) { this.start(this.mcu.flash); }
            const { mcu } = this;
            if (mcu.core.PC < 0x4000) { this.emulateFlashRom(); }
            const cycles = mcu.core.executeInstruction();
            const elapsed = cycles * 1e9 / mcu.clkSys;
            this.cycle += cycles;
            this.ns += elapsed;
            this.clock.tick(elapsed);
            for (const pio of mcu.pio) {
                for (const sm of pio.machines) {
                    if (!sm.enabled) { continue; }
                    sm.nextCycle ??= this.cycle;
                    while (sm.nextCycle <= this.cycle) {
                        const before = sm.cycles;
                        sm.step();
                        sm.nextCycle += Math.max(1, sm.cycles - before) * (sm.clockDivInt + sm.clockDivFrac / 256);
                        if (pio === mcu.pio[0] && sm.index === 0) { this.decodeI2s(); }
                    }
                }
            }
            const tail = ((mcu.dma.channels[0].readAddr + mcu.dma.channels[1].readAddr) >> 2) & 255;
            this.minFill = Math.min(this.minFill, (this.word('g_audio_head') - tail) & 255);
        }
    }

    /* PC side: port 0 = data, 1 = status, 2 = control. Control bits 0, 1 and 3 are inverted on the connector. */
    outb(port, value) {
        if (port === 0) {
            this.inputs = (this.inputs & ~0x1FE) | (value << PIN.D0);
        } else {
            this.inputs = (this.inputs & ~0x1E00) | (((value ^ 0x0B) & 0x0F) << 9);
        }
        this.run(this.ioNs);
    }
    status() {
        this.run(this.ioNs);
        return (this.pin(PIN.BUSY) ? 0 : 0x80) | (this.pin(PIN.ACK) << 6) | (this.pin(PIN.PE) << 5) |
            (this.pin(PIN.SELECT) << 4) | (this.pin(PIN.ERROR) << 3);
    }

    /* Register writes that the firmware captured since the last call. */
    captured() {
        const words = [];
        for (const head = this.word('g_cmd_head'); this.fifoSeen !== head; this.fifoSeen = (this.fifoSeen + 1) % FIFO_SIZE) {
            words.push(this.mcu.readUint16(this.symbols.g_cmd_fifo + this.fifoSeen * 2));
        }
        return words;
    }
}

/* One tone for each synth as captured words: data in bits 0..7, STROBE in bit 8, target in bits 9..10. */
const registers = (list) => list.flatMap(([reg, value]) => [reg, 0x100 | value]);
const SID_440HZ = Math.round(440 * 16777216 / 894886);
const saa1099 = (n) => 7159090 / 512 * 8 / (511 - n); /* Octave 3 */
export const TONES = {
    OPL2: { mode: 4, pitch: [440, 440], words: registers([[0x20, 0x21], [0x40, 0x3F], [0x60, 0xF0], [0x80, 0x0F], [0x23, 0x21],
        [0x43, 0x00], [0x63, 0xF0], [0x83, 0x0F], [0xC0, 0x01], [0xA0, 0x44], [0xB0, 0x32]]) },
    TND: { mode: 5, pitch: [440.4, 440.4], words: [0x18E, 0x10F, 0x190, 0x1BF, 0x1DF, 0x1FF] },
    CMS: { mode: 6, pitch: [saa1099(33), saa1099(200)], words: [0, 0x200].flatMap((chip) =>
        [[0x1C, 0x02], [0x1C, 0x01], [0x00, chip ? 0xF0 : 0x0F], [0x08, chip ? 200 : 33], [0x10, 0x03], [0x14, 0x01]]
            .flatMap(([reg, value]) => [chip | 0x100 | reg, chip | value])) },
    MIDI: { mode: 7, pitch: [440, 440], words: [0x1FF, 0x13F, 0xC0, 80, 0x90, 69, 120] },
    SID: { mode: 8, pitch: [440, 440], words: registers([[0x18, 0x0F], [0x05, 0x00], [0x06, 0xF0], [0x00, SID_440HZ & 255],
        [0x01, SID_440HZ >> 8], [0x04, 0x21]]) },
    AY: { mode: 9, pitch: [440.4, 440.4], words: registers([[7, 0x3E], [0, 254], [1, 0], [8, 15]]) }
};

/* Autocorrelation: the first strong peak is one period. A peak some periods later gives the precision. */
export function pitch(frames, channel = 0) {
    const x = frames.map((f) => f[channel]);
    const mean = x.reduce((a, b) => a + b, 0) / x.length;
    const n = x.length >> 1;
    const r = [];
    for (let lag = 0; lag < n; ++lag) {
        r[lag] = 0;
        for (let i = 0; i < n; ++i) { r[lag] += (x[i] - mean) * (x[i + lag] - mean); }
    }
    const top = (from, to) => {
        let best = from;
        for (let lag = from; lag < to; ++lag) { if (r[lag] > r[best]) { best = lag; } }
        return best;
    };
    const fall = r.findIndex((v) => v < 0);
    if (fall < 0) { return 0; }
    const peak = r[top(fall, n)];
    if (peak <= 0) { return 0; }
    const rise = r.findIndex((v, lag) => lag > fall && v > 0.7 * peak);
    let period = top(rise, Math.floor(rise * 1.3));
    for (let k = 2; k * period + 4 < n; ++k) { period = top(Math.round(k * period) - 4, Math.round(k * period) + 5) / k; }
    return 96000 / period;
}

export const near = (target, tolerance) => (x) => Math.abs(x - target) <= tolerance;

export let failures = 0;
export function check(name, actual, expected) {
    const isRule = typeof expected === 'function';
    const ok = isRule ? expected(actual) : JSON.stringify(actual) === JSON.stringify(expected);
    if (!ok) { failures++; }
    if (!ok || process.env.VERBOSE) {
        console.log((ok ? 'ok   ' : 'FAIL ') + name + ': ' + JSON.stringify(actual) +
            (ok || isRule ? '' : ', expected ' + JSON.stringify(expected)));
    }
}
