/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * Replays the DOS driver port writes to the RP2040 firmware and checks the captured
 * writes, the status lines and the I2S or PWM output.
 *
 * Usage: node tests/rp2040/bus.mjs <bootrom.bin> [build directory]
 * Needs: npm install --no-save rp2040js@1.4.4, arm-none-eabi-nm, and the RP2040 B2 boot ROM from
 * https://github.com/raspberrypi/pico-bootrom-rp2040/releases (convert the ELF to binary).
 * Set ONLY=name,name to run some tests and VERBOSE=1 to print all results.
 */
import { Board, PIN, TONES, Updater, check, failures, near, pitch } from './board.mjs';

const [bootrom, buildDir = 'build/rp2040/rp2040'] = process.argv.slice(2);

function selectMode(b, id) {
    b.modeRequest(id);
    check('mode', b.mode, id);
}

/* lpt_write_pulse in dos/snd2lpt/resident.inc */
function pulse(b, value, pre, fall) {
    b.outb(0, value);
    if (pre) { b.outb(2, pre); }
    b.outb(2, fall);
    b.run(b.ioNs);
    b.outb(2, 0x04);
}

/* tnd_dispatch in dos/snd2lpt/drv_tnd.inc */
function writeTandy(b, value) {
    b.outb(0, value);
    b.outb(2, 0x08);
    b.run(b.ioNs);
    b.outb(2, 0x0C);
    let polls = 0;
    while (polls < 64 && (b.status() & 0x40)) { polls++; }
    check('ACK LOW polls', polls, (n) => n <= 1);
    const start = b.ns;
    while (b.ns - start < 50e3 && !(b.status() & 0x40)) { }
    check('ACK pulse us', (b.ns - start) / 1e3, (us) => us > 4 && us < 9);
}


/* Control bytes from the DOS drivers. Index = target * 2 + flag. */
const OPL_PULSES = [[0x0D, 0x09], [0x0C, 0x08], [0x05, 0x01]];
const writeOpl = (b, word) => pulse(b, word & 0xFF, ...OPL_PULSES[word >> 8]);
const CMS_PULSES = [[0x0D, 0x09], [0x0C, 0x08], [0x07, 0x03], [0x06, 0x02]];
const AY_PULSES = [[0x05, 0x0D], [0x00, 0x0C], [0x05, 0x07], [0x00, 0x06], [0x05, 0x01]];
const writeWord = {
    OPL2: writeOpl,
    OPL3: writeOpl,
    TND: (b, word) => writeTandy(b, word & 0xFF),
    CMS: (b, word) => pulse(b, word & 0xFF, ...CMS_PULSES[word >> 8]),
    MIDI: (b, word) => b.sendMidi(word),
    SID: (b, word) => pulse(b, word & 0xFF, ...AY_PULSES[word >> 8]),
    AY: (b, word) => pulse(b, word & 0xFF, ...AY_PULSES[word >> 8])
};

function tone(b, name) {
    const { mode, words, pitch: expected } = TONES[name];
    selectMode(b, mode);
    b.outb(2, name === 'TND' ? 0x08 : 0x04);
    b.captured();
    for (const word of words) { writeWord[name](b, word); }
    check('captured words', b.captured(), words);
    b.run(15e6);
    b.frames = [];
    b.minFill = Infinity;
    b.run(25e6);
    check('minimum ring fill', b.minFill, (n) => n >= 128);
    check('left pitch', pitch(b.frames, 0), near(expected[0], 2));
    check('right pitch', pitch(b.frames, 1), near(expected[1], 2));
}


const peak = (frames) => Math.max(...frames.flat().map(Math.abs));
const spread = (frames, channel) => Math.max(...frames.map((f) => f[channel])) - Math.min(...frames.map((f) => f[channel]));

const tests = {
    boot(b) {
        const start = b.ns;
        b.frames = [];
        b.run(5e6);
        check('sysclk', b.mcu.clkSys, 153.6e6);
        check('frame rate', b.frames.length / (b.ns - start) * 1e9, near(96000, 200));
        check('pins', [PIN.ERROR, PIN.ACK, PIN.BUSY, PIN.PE, PIN.SELECT].map((p) => b.pin(p)), [0, 0, 0, 0, 0]);
        check('silence', peak(b.frames), 0);
    },

    modeSwitch(b) {
        check('multi-device modes', b.features(), 0xBFFF47FF);
        b.ioNs = 350;
        for (const mode of [5, 6, 4, 10]) {
            selectMode(b, mode);
            check('feature query in mode ' + mode, b.features(), 0xBFFF47FF);
            check('no writes to mode ' + mode, b.captured(), []);
            if (mode === 5) check('Tandy ACK after discovery', b.pin(PIN.ACK), 1);
        }
        b.ioNs = 1000;
        selectMode(b, 0);
        b.outb(0, 0);
        b.run(10e6); /* A constant Covox level charges the DC filter. */
        selectMode(b, 4);
        b.frames = [];
        b.run(4e6);
        check('silent OPL2 after Covox', peak(b.frames), 0);
        check('GM.DLS bank', b.word('gm_bank_blob'), 0x42574D47);
        b.start(b.firmware);
        check('GM without a sample bank', b.features(), 0xBFFF477F);
    },

    covox(b) {
        selectMode(b, 0);
        const start = b.ns;
        b.frames = [];
        for (let step = 0; b.ns - start < 20e6; ++step) { /* 32 steps of 31.25 us */
            b.outb(0, Math.round(128 + 100 * Math.sin(step * 2 * Math.PI / 32)));
            b.run(30250);
        }
        check('pitch', pitch(b.frames), near(1000, 5));
        check('level', peak(b.frames.slice(-500)), near(25600, 1500));
    },

    stereo(b) {
        selectMode(b, 1);
        for (const [value, level] of [[0x80, 1], [0x7F, 0]]) { b.outb(0, value); check('BUSY = D7', b.pin(PIN.BUSY), level); }
        const write = (value, control) => { b.outb(0, value); b.outb(2, control); b.outb(2, 0x0B); };
        write(0x80, 0x09);
        write(0x80, 0x0A);
        b.run(1e6);
        b.frames = [];
        for (let i = 0; i < 40; ++i) { write(i & 1 ? 0xC0 : 0x40, 0x09); write(0x80, 0x0A); b.run(500e3); }
        check('left', spread(b.frames, 0), near(32768, 2500));
        check('right', spread(b.frames, 1), (x) => x < 500);
        selectMode(b, 0);
        check('BUSY released', b.pin(PIN.BUSY), 0);
    },

    ftl(b) {
        selectMode(b, 2);
        b.outb(2, 0x03);
        check('PE = SELIN high', b.pin(PIN.PE), 1);
        b.outb(2, 0x0B);
        check('PE = SELIN low', b.pin(PIN.PE), 0);
    },

    dss(b) {
        selectMode(b, 3);
        const write = (value) => { b.outb(0, value); b.outb(2, 0x0C); b.outb(2, 0x04); };
        b.outb(2, 0x04);
        b.run(5e6);
        let count = 0;
        while (count < 40 && !(b.status() & 0x40)) { write(0x20 + count); count++; }
        check('writes until full', count, (n) => n === 16 || n === 17);
        const start = b.ns;
        while (b.ns - start < 1e6 && (b.status() & 0x40)) { }
        check('full clears in us', (b.ns - start) / 1e3, (us) => us < 145);
        b.run(4e6);
        b.frames = [];
        for (let i = 0; i < 140; ++i) { while (b.status() & 0x40) { } write(i % 14 < 7 ? 0x40 : 0xC0); }
        check('pitch', pitch(b.frames.slice(0, 1600)), near(500, 6)); /* 7000 / 14 */
    },

    opl2: (b) => tone(b, 'OPL2'),
    opl3(b) {
        tone(b, 'OPL3');
        const write = (reg, value) => {
            writeOpl(b, (reg & 0xFF) | ((reg & 0x100) << 1));
            writeOpl(b, 0x100 | value);
        };
        write(0xC0, 0x20);
        write(0x1C3, 0x10);
        b.run(5e6);
        b.frames = [];
        b.run(25e6);
        check('live pan left', pitch(b.frames, 0), near(660, 2));
        check('live pan right', pitch(b.frames, 1), near(440, 2));
        write(0x1B0, 0x13);
        b.run(10e6);
        b.frames = [];
        b.run(5e6);
        check('four-operator key off', spread(b.frames, 0), (n) => n < 100);
        check('other bank still plays', spread(b.frames, 1), (n) => n > 1000);

        write(0x104, 0);
        for (const bank of [0, 256]) {
            for (let c = 0; c < 9; ++c) {
                const slot = Math.floor(c / 3) * 8 + c % 3;
                for (const op of [slot, slot + 3]) {
                    write(bank + 0x20 + op, 0xE1);
                    write(bank + 0x40 + op, 12);
                    write(bank + 0x60 + op, 0xF1);
                    write(bank + 0x80 + op, 0x1F);
                    write(bank + 0xE0 + op, c % 8);
                }
                write(bank + 0xC0 + c, bank ? 0x1E : 0x2E);
                write(bank + 0xA0 + c, 0x44 + c * 5);
                write(bank + 0xB0 + c, 0x32);
                b.run(150e3);
            }
        }
        for (const pairs of [0, 63]) {
            write(0x104, pairs);
            b.run(5e6);
            b.minFill = Infinity;
            b.run(25e6);
            check('minimum ring fill with 36 operators, pair mask ' + pairs, b.minFill, (n) => n >= 64);
        }
    },
    tandy: (b) => tone(b, 'TND'),
    cms: (b) => tone(b, 'CMS'),
    sid: (b) => tone(b, 'SID'),

    midi(b) {
        tone(b, 'MIDI');
        /* All 24 voices and running-status writes at the MPU-401 rate. */
        for (let i = 0; i < 24; ++i) { b.sendMidi(40 + i * 2, 127); }
        b.run(3e6);
        b.minFill = Infinity;
        for (let i = 0; i < 40; ++i) { b.sendMidi(i & 1 ? 52 : 53, 127); b.run(320e3); }
        check('minimum ring fill under load', b.minFill, (n) => n >= 64);
    },

    mt32(b) {
        const send = b.sendMidi.bind(b);
        const assign = (offset, ...channels) => {
            const data = [0x10, 0, offset, ...channels];
            send(0xF0, 0x41, 0x10, 0x16, 0x12, ...data, -data.reduce((a, v) => a + v) & 127, 0xF7);
        };
        const listen = () => {
            b.run(20e6);
            b.frames = [];
            b.run(25e6);
            return b.frames;
        };
        selectMode(b, 7);
        send(0xB1, 64, 127); /* The old channel owns the sustain pedal. */
        assign(0x0D, 0);
        send(0xF0, 0x41, 0x10, 0x16, 0x12, 0x10, 0, 0x0D, 1, 0, 0xF7); /* Bad checksum. */
        send(0xB1, 64, 0, 0x91, 69, 120);
        check('previous receive channel is silent', peak(listen()), 0);
        send(0xC0, 72, 0x90, 69, 120); /* MT-32 program 72 maps to GM flute. */
        check('part 1 on channel 1', pitch(listen()), near(440, 2));
        for (const [pan, side] of [[0, 0], [127, 1]]) {
            send(0xB0, 10, pan);
            const frames = listen();
            check('held note on selected side', spread(frames, side), (n) => n > 1000);
            check('held note on opposite side', spread(frames, 1 - side), (n) => n < 100);
        }
        send(0xB0, 10, 64, 0x80, 69, 0);
        b.run(140e6);
        check('no sustain from previous channel', spread(listen(), 0), (n) => n < 100);
        send(0x90, 69, 120, 0xB0, 121, 0, 0xE0, 127, 127);
        check('MT-32 octave bend after CC121', pitch(listen()), near(880, 4));
        assign(0x0D, 16);
        send(0x90, 69, 120);
        check('part off', spread(listen(), 0), (n) => n < 50);
        send(0xF0, 0x7E, 0x7F, 9, 1, 0xF7, 0xC0, 73, 0x90, 69, 120);
        check('GM On restores channel 1', pitch(listen()), near(440, 2));

        selectMode(b, 7);
        send(0xB1, 7, 0); /* Mute part 1 before both parts receive channel 1. */
        assign(0x0D, 0, 0, 3, 4, 5, 6, 7, 8, 15);
        send(0xC0, 72, 0x90, 69, 120);
        check('part 2 also receives channel 1', pitch(listen()), near(440, 2));
        assign(0x0E, 16);
        send(0x99, 38, 120);
        check('original rhythm channel is silent', spread(listen(), 0), (n) => n < 50);
        send(0x9F, 38, 120);
        check('rhythm on channel 16', spread(listen(), 0), (n) => n > 100);
    },

    ay(b) {
        tone(b, 'AY');
        const other = [0x201, 0x305, 0x499]; /* Chip 1 address and data, then DAC. */
        for (const word of other) { writeWord.AY(b, word); }
        check('chip 1 and DAC words', b.captured(), other);
    },

    /* echo_frame in dos/snd2lpt/diag.inc */
    diag(b) {
        const drive = (levels) => { b.outb(0, levels & 0xFF); b.outb(2, (levels >> 8) ^ 0x0B); };
        const echo = (levels) => {
            drive(levels);
            b.run(20e6);
            let data = levels & 0xFF, ack = 0, busy = 0, pe = 0, select = 0, error = 0;
            for (let bit = 0; bit < 16; ++bit) {
                data ^= 0xFF;
                b.outb(0, data);
                b.run(31 * b.ioNs);
                const s = b.status();
                ack |= ((s >> 6) & 1) << bit;
                busy |= ((s >> 7) ^ 1) << bit;
                pe |= ((s >> 5) & 1) << bit;
                select |= ((s >> 4) & 1) << bit;
                error |= ((s >> 3) & 1) << bit;
            }
            return [ack ^ 0xA000, busy ^ 0x3000, pe ^ 0x5000, select ^ 0x6000, error ^ 0x9000];
        };
        b.command(0xFF);
        for (const levels of [0x000, 0xFFF, 0x001, 0x080, 0x100, 0x200, 0x400, 0x800, 0x7FE]) {
            check('echo ' + levels.toString(16), echo(levels), Array(5).fill(levels));
        }
        drive(0);
        b.run(650e6);
        selectMode(b, 6); /* The board takes commands again after the echo timeout. */
    },

    flash(b) {
        const installed = b.mcu.flash.slice(0, 65536);
        /* Leave one byte in the last 256-byte flash page. DOS sends 128-byte pages. */
        const firmware = b.firmware;
        const image = Buffer.concat([firmware, Buffer.alloc(257 - firmware.length % 256, 0xA5)]);
        const pages = Array.from({ length: Math.ceil(image.length / 128) }, (_, i) =>
            Buffer.concat([image.subarray(i * 128, i * 128 + 128), Buffer.alloc(128, 0xFF)]).subarray(0, 128));

        const broken = new Updater(b);
        check('device information', broken.info, [0x40, 7, 0xC0, 0x40 ^ 7 ^ 0xC0 ^ 0xA5]);
        check('page', broken.page(0, pages[1]), 0x5A);
        b.clock.tick(5e9); /* The host stops here. */
        b.run(1e6);
        selectMode(b, 6);
        check('flash after a broken transfer', Buffer.compare(installed, b.mcu.flash.slice(0, 65536)), 0);

        const empty = new Updater(b);
        empty.send('GO');
        check('reject empty image', empty.receive(), 0xE3);

        const gap = new Updater(b);
        check('first page', gap.page(0, pages[0]), 0x5A);
        check('skipped page', gap.page(2, pages[2]), 0xE3);
        gap.send('GO');
        check('reject GO after a skipped page', gap.receive(), 0xE3);
        check('flash after a skipped page', Buffer.compare(installed, b.mcu.flash.slice(0, 65536)), 0);

        const update = new Updater(b);
        check('page out of range', update.page(512, pages[0]), 0xE3);
        check('damaged page', update.page(0, pages[0], 1), 0xE1);
        check('all pages', new Set(pages.map((data, i) => update.page(i, data))), (s) => s.size === 1 && s.has(0x5A));
        update.send('GO');
        check('flash write status', update.receive(), 0x5A);
        check('new image in flash', Buffer.compare(image, b.mcu.flash.slice(0, image.length)), 0);
        check('flash padding', b.mcu.flash.slice(image.length, image.length + 255).every((v) => v === 0xFF), true);
        check('bank after FLASH', b.bank.compare(b.mcu.flash, 65536, 65536 + b.bank.length), 0);
        b.run(1e6);
        check('mode after restart', b.mode, 4);
        selectMode(b, 5);
    },

    flashBank(b) {
        const original = b.mcu.flash.slice(0, 65536);
        const bank = Buffer.alloc(4096 + 256, 0x34);
        bank.write('GMWB');
        const app = Buffer.alloc(Math.ceil(b.firmware.length / 128) * 128, 0xFF);
        b.firmware.copy(app);
        b.flashBits = 21;
        const small = new Updater(b);
        check('stage first page', small.page(0, app.subarray(0, 128)), 0x5A);
        check('reject GM on 2 MiB', small.bank(25058), 0xE4);
        small.send('GO');
        check('no write after size error', small.receive(), 0xE4);
        check('old app on small flash', Buffer.compare(original, b.mcu.flash.slice(0, 65536)), 0);

        b.flashBits = 22;
        const tag = 65536 + 1151944;
        b.mcu.flash.set(Buffer.from('LA32'), tag);
        const broken = new Updater(b);
        check('stage a different app', broken.page(0, Buffer.alloc(128)), 0x5A);
        check('start bank', broken.bank(bank.length / 128), 0x5A);
        for (let i = 0; i < 32; ++i) {
            check('bank page ' + i, broken.page(512 + i, bank.subarray(i * 128, i * 128 + 128)), 0x5A);
        }
        check('withhold GM header', b.mcu.flash[65536], 0xFF);
        check('clear old Roland tag', b.mcu.flash[tag], 0xFF);
        broken.send('GO');
        check('reject short bank', broken.receive(), 0xE3);
        b.run(1e6);
        check('keep old app', Buffer.compare(original, b.mcu.flash.slice(0, 65536)), 0);

        const update = new Updater(b);
        for (let i = 0; i < app.length; i += 128) {
            check('application', update.page(i / 128, app.subarray(i, i + 128)), 0x5A);
        }
        check('start next bank', update.bank(bank.length / 128), 0x5A);
        check('damaged bank page', update.page(512, bank.subarray(0, 128), 1), 0xE1);
        for (let i = 0; i < bank.length; i += 128) {
            check('bank data', update.page(512 + i / 128, bank.subarray(i, i + 128)), 0x5A);
        }
        update.send('GO');
        check('commit both', update.receive(), 0x5A);
        check('entire bank', bank.compare(b.mcu.flash, 65536, 65536 + bank.length), 0);
        b.run(1e6);
        check('boot after bank update', b.mode, 4);
    },

    /* Back-to-back OPL2 writes with short port cycles. */
    fast(b) {
        for (const ns of [500, 350]) {
            b.ioNs = 1000;
            selectMode(b, 4);
            b.outb(2, 0x04);
            b.captured();
            b.ioNs = ns;
            const sent = [], received = [];
            for (let i = 0; i < 300; ++i) {
                const flag = i & 1, value = (i * 37) & 0xFF;
                b.outb(0, value);
                b.outb(2, flag ? 0x0C : 0x0D);
                b.outb(2, flag ? 0x08 : 0x09);
                b.outb(2, 0x04);
                sent.push(flag << 8 | value);
                received.push(...b.captured());
            }
            b.run(5000);
            received.push(...b.captured());
            check('words at ' + ns + ' ns per port write', received, sent);
        }
    }
};

const only = process.env.ONLY?.split(',');
for (const [name, test] of Object.entries(tests)) {
    if (only && !only.includes(name)) { continue; }
    const before = failures;
    test(new Board(bootrom, buildDir));
    console.log((failures === before ? 'PASS ' : 'FAIL ') + name);
}
process.exit(failures ? 1 : 0);
