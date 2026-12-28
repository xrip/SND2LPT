/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/* RP2040 firmware in rp2040js with LPT input and I2S or PWM output. */
import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { Simulator, ConsoleLogger, LogLevel } from 'rp2040js';

export const PIN = { D0: 1, ERROR: 13, ACK: 14, BUSY: 15, PE: 16, SELECT: 17 };
const FIFO_SIZE = 256;

/* The transfer functions in dos/snd2lpt/flash.inc */
export class Updater {
    constructor(board) {
        this.board = board;
        board.command(0xED);
        this.clock = 0;
        this.send('VOXF');
        this.info = [this.receive(), this.receive(), this.receive(), this.receive()];
    }
    send(bytes) {
        for (const byte of Buffer.from(bytes)) {
            const { board } = this;
            this.clock ^= 1;
            board.outb(0, byte);
            board.outb(2, this.clock ? 0x0F : 0x0B);
            const start = board.ns;
            while ((board.status() >> 6 & 1) !== this.clock) {
                if (board.ns - start > 100e6) { throw new Error('no ACK'); }
            }
        }
    }
    receive() {
        let value = 0;
        for (let bit = 0; bit < 8; ++bit) {
            this.board.outb(2, 0x0F);
            this.board.run(63 * this.board.ioNs);
            value |= (this.board.status() >> 6 & 1) << bit;
            this.board.outb(2, 0x0B);
            this.board.run(32 * this.board.ioNs);
        }
        return value;
    }
    page(index, data, damage = 0) {
        const bytes = [index & 255, index >> 8, ...data];
        const sums = [bytes.reduce((a, b) => a ^ b), bytes.reduce((a, b) => a + b) & 255];
        this.send(['P'.charCodeAt(0), index & 255, index >> 8, 0, data[0] ^ damage, ...data.subarray(1), ...sums]);
        return this.receive();
    }
    bank(pages) {
        const lo = pages & 255, hi = pages >> 8;
        this.send([0x42, lo, hi, 0xA5 ^ lo ^ hi]);
        return this.receive();
    }
}

export class Board {
    constructor(bootromPath, buildDir) {
        this.name = ['RP2040PW', 'RP2040', 'RP32LAPW', 'RP32LA'].find(n => existsSync(buildDir + '/' + n + '.elf'));
        this.pwm = this.name.endsWith('PW');
        const path = buildDir + '/' + this.name;
        const nm = execFileSync('arm-none-eabi-nm', [path + '.elf'], { encoding: 'utf8', maxBuffer: 1 << 26 });
        this.symbols = Object.fromEntries(nm.split(/\r?\n/).map((line) => line.split(' ')).filter((f) => f.length === 3)
            .map(([address, , name]) => [name, parseInt(address, 16)]));
        this.bootrom = new Uint32Array(new Uint8Array(readFileSync(bootromPath)).buffer);

        this.ns = 0;
        this.ioNs = 1000; /* Time of one PC port access. */
        this.inputs = 0;
        this.frames = [];
        this.shift = this.bclk = this.lrclk = this.left = 0;
        this.minFill = Infinity;
        this.firmware = readFileSync(path + '.bin');
        this.bank = this.symbols.gm_bank_blob ? readFileSync(buildDir + '/gm_bank.bin') :
            this.symbols.la_pcm ? readFileSync(buildDir + '/roland.bin') : null;
        if (this.bank) {
            const uf2 = readFileSync(path + '.uf2');
            const flash = Buffer.alloc(4 << 20, 0xFF);
            for (let i = 0; i < uf2.length; i += 512) {
                const address = uf2.readUInt32LE(i + 12) - 0x10000000;
                uf2.copy(flash, address, i + 32, i + 32 + uf2.readUInt32LE(i + 16));
            }
            check('UF2 application', this.firmware.compare(flash, 0, this.firmware.length), 0);
            check('UF2 bank', this.bank.compare(flash, 65536, 65536 + this.bank.length), 0);
            this.start(flash);
        } else {
            this.start(this.firmware);
        }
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
        if (this.pwm) {
            const { pwm, dma } = rp2040;
            const interrupt = pwm.channelInterrupt.bind(pwm);
            pwm.channelInterrupt = (slice) => {
                interrupt(slice);
                if (slice !== 5) { return; } // GP26 and GP27
                /* rp2040js holds DREQ high. Each PWM wrap must request only one frame. */
                dma.clearDREQ(24 + slice);
                const { cc, top } = pwm.channels[slice];
                const sample = (level) => (level - ((top + 1) >> 1)) * 65536 / (top + 1);
                this.frames.push([sample(cc & 0xFFFF), sample(cc >>> 16)]);
            };
        }
        Object.defineProperty(this.mcu, 'gpioValues', { get: () => this.inputs });
        this.mcu.peripherals[0x40058].onWatchdogTrigger = () => { this.restart = true; };
        this.romErase = this.romFunction('RE');
        this.romProgram = this.romFunction('RP');
        this.restart = false;
        this.cycle = 0;
        this.fifoSeen = 0;
        this.initCores?.();
        this.run(20e6); /* Boot time */
    }

    romFunction(code) {
        const wanted = code.charCodeAt(0) | code.charCodeAt(1) << 8;
        let entry = this.mcu.readUint16(0x14);
        while (this.mcu.readUint16(entry) !== wanted) { entry += 4; }
        return this.mcu.readUint16(entry + 2) & ~1;
    }

    /* Simulate the chip ID and the two flash operations missing from rp2040js. */
    emulateFlashRom() {
        const { core, flash, sram } = this.mcu;
        const [offset, second, third] = core.registers;
        if (core.PC === this.symbols.flash_do_cmd_cs) {
            if (third !== 4 || this.mcu.readUint8(offset) !== 0x9F) throw Error('Unexpected flash command');
            sram.set([0, 0xEF, 0x40, this.flashBits ?? 22], second - 0x20000000);
        } else if (core.PC === this.romErase) {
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
        const pins = this.mcu.pio[0].pinValues >>> 26;
        const bclk = (pins >> 1) & 1;
        if (bclk && !this.bclk) {
            const lrclk = (pins >> 2) & 1;
            this.shift = ((this.shift << 1) | (pins & 1)) & 0xFFFF;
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
            if (mcu.core.PC < 0x4000 || mcu.core.PC === this.symbols.flash_do_cmd_cs) this.emulateFlashRom();
            const cycles = this.stepCores ? this.stepCores() : mcu.core.executeInstruction();
            const elapsed = cycles * 1e9 / mcu.clkSys;
            this.cycle += cycles;
            this.ns += elapsed;
            this.clock.tick(elapsed);
            for (const pio of mcu.pio) {
                for (const sm of pio.machines) {
                    if (!sm.enabled) {
                        /* Do not replay disabled cycles when capture resumes after FLASH. */
                        sm.nextCycle = undefined;
                        continue;
                    }
                    sm.nextCycle ??= this.cycle;
                    while (sm.nextCycle <= this.cycle) {
                        const before = sm.cycles;
                        sm.step();
                        sm.nextCycle += Math.max(1, sm.cycles - before) * (sm.clockDivInt + sm.clockDivFrac / 256);
                        if (pio === mcu.pio[0] && sm.index === 0) { this.decodeI2s(); }
                    }
                }
            }
            const mask = this.pwm && this.symbols.la_pcm ? 1023 : 255;
            const tail = ((mcu.dma.channels[0].readAddr + mcu.dma.channels[1].readAddr) >> 2) & mask;
            this.minFill = Math.min(this.minFill, (this.word('g_audio_head') - tail) & mask);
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

    features() {
        const wait = (address, expected) => {
            this.outb(0, address);
            for (let i = 0; i < 16384; ++i) {
                if (((this.status() >> 6) & 1) === expected) return;
            }
            throw Error('No capability handshake');
        };
        this.outb(0, 0xF8);
        this.outb(2, 0x0F);
        this.run(33 * this.ioNs);
        this.outb(0, 0x9F);
        this.outb(2, 0x0E);
        wait(0x9F, 1);
        wait(0x9E, 0);
        wait(0x9F, 1);
        const read = base => {
            let bits = 0;
            for (let i = 0; i < 32; ++i) {
                this.outb(0, base + i);
                this.run(32 * this.ioNs);
                bits |= ((this.status() >> 6) & 1) << i;
            }
            return bits >>> 0;
        };
        const reply = read(0x80);
        check('inverse capability reply', read(0x40), ~((reply >>> 1) | (reply << 31)) >>> 0);
        this.outb(2, 0x0F);
        this.outb(0, 0);
        this.run(2e6);
        return reply;
    }

    command(byte) {
        const hold = this.symbols.la_pcm ? 2e6 : 200e3;
        this.outb(0, byte);
        this.outb(2, 0x0E);
        this.run(hold);
        this.outb(0, 0);
        this.outb(2, 0x0B);
        this.run(hold);
    }

    modeRequest(mode) {
        let cmd = 0xC0 | ((mode + 2) << 1);
        for (let bits = cmd; bits; bits &= bits - 1) cmd ^= 1;
        this.command(cmd);
        this.captured();
    }

    /* S2P uses STROBE to distinguish MPU commands from MIDI data. */
    sendMidi(...words) {
        for (const word of words) {
            const port = word & 0x100 ? 0 : 1;
            this.outb(0, word & 255);
            this.outb(2, port);
            this.run(this.ioNs);
            this.outb(2, port | 4);
        }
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
const registers = (list) => list.flatMap(([reg, value]) => [(reg & 255) | ((reg & 256) << 1), 0x100 | value]);
const SID_440HZ = Math.round(440 * 16777216 / 894886);
const saa1099 = (n) => 7159090 / 512 * 8 / (511 - n); /* Octave 3 */
export const TONES = {
    OPL2: { mode: 4, pitch: [440, 440], words: registers([[0x20, 0x21], [0x40, 0x3F], [0x60, 0xF0], [0x80, 0x0F], [0x23, 0x21],
        [0x43, 0x00], [0x63, 0xF0], [0x83, 0x0F], [0xC0, 0x01], [0xA0, 0x44], [0xB0, 0x32]]) },
    TND: { mode: 5, pitch: [440.4, 440.4], words: [0x18E, 0x10F, 0x190, 0x1BF, 0x1DF, 0x1FF] },
    CMS: { mode: 6, pitch: [saa1099(33), saa1099(200)], words: [0, 0x200].flatMap((chip) =>
        [[0x1C, 0x02], [0x1C, 0x01], [0x00, chip ? 0xF0 : 0x0F], [0x08, chip ? 200 : 33], [0x10, 0x03], [0x14, 0x01]]
            .flatMap(([reg, value]) => [chip | 0x100 | reg, chip | value])) },
    MIDI: { mode: 7, pitch: [440, 440], words: [0x1FF, 0x13F, 0xC0, 73, 0x90, 69, 120] },
    SID: { mode: 8, pitch: [440, 440], words: registers([[0x18, 0x0F], [0x05, 0x00], [0x06, 0xF0], [0x00, SID_440HZ & 255],
        [0x01, SID_440HZ >> 8], [0x04, 0x21]]) },
    AY: { mode: 9, pitch: [440.4, 440.4], words: registers([[7, 0x3E], [0, 254], [1, 0], [8, 15]]) },
    /* Left: two operators. Right: only the last carrier of a four-operator pair. */
    OPL3: { mode: 10, pitch: [440, 660], words: registers([
        [0x105, 1], [0x104, 8],
        [0x23, 0x21], [0x63, 0xF0], [0x83, 0x0F], [0xC0, 0x10], [0xA0, 0x44], [0xB0, 0x32],
        [0x12B, 0x21], [0x16B, 0xF0], [0x18B, 0x0F], [0x1C3, 0x20], [0x1A0, 0x66], [0x1B0, 0x33]
    ]) }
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
