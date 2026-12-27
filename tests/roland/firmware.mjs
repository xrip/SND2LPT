/* Run after oracle.py. Check the installed UF2, S2P input and physical audio stream in rp2040js. */
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { failures, Updater } from '../rp2040/board.mjs';
import { RolandBoard } from './dual.mjs';

const [bootrom, build = 'build/rp2040-roland/rp2040'] = process.argv.slice(2);
const board = new RolandBoard(bootrom, build);
assert(board.launched && board.firmware.length <= 65536);
assert.equal(board.symbols.la_pcm, 0x10010000);
assert.equal(board.word('la_bank_tag'), 0x3233414C);
assert.equal(board.mode, 12);
assert.equal(board.features(), 0xBFFF5800);
const hz = board.mcu.clkSys;
assert([128e6, 200e6, 250e6, 256e6, 400e6].includes(hz));
assert.equal((board.mcu.readUint32(0x40064000) >> 4) & 15, hz === 400e6 ? 15 : hz === 128e6 ? 11 : 12);
const repeat = board.pwm ? (hz === 200e6 || hz === 250e6 ? 5 : 4) : 1;
const divider = board.pwm && hz === 250e6 ? 1.25 : 1;
const period = hz / (32000 * repeat * divider);
if (board.pwm) {
    const slice = board.mcu.pwm.channels[5];
    assert.equal(slice.div, divider * 16);
    assert.equal(slice.top + 1, period);
}

function output(model) {
    const raw = readFileSync('build/la-dev/' + model + '.raw');
    const dc = [0, 0];
    const expected = [];
    for (let i = 0; i < raw.length; i += 4) {
        const frame = [0, 1].map(ch => {
            const y = raw.readInt16LE(i + 2 * ch) - (dc[ch] >> 12);
            dc[ch] += y;
            const sample = Math.max(-32768, Math.min(32767, y));
            const duty = ((sample + 32768) * period) >>> 16;
            return board.pwm ? (duty - (period >> 1)) * 65536 / period : sample;
        });
        for (let j = 0; j < repeat; ++j) expected.push(frame);
    }
    return expected;
}

const audible = ([l, r]) => l || r;
for (const [model, id] of [['MT32', 11], ['CM32L', 12]]) {
    board.modeRequest(id);
    assert.equal(board.mode, id);
    board.modeRequest(7);
    assert.equal(board.mode, id);
    board.sendMidi(0x1FF, 0x13F, 0xC1, 0);
    board.run(8e6);
    board.frames = [];
    board.minFill = Infinity;
    const dispatches = board.dispatches;
    const startNs = board.ns;
    board.sendMidi(0x91, 60, 0xF8, 100);
    board.run(72e6);
    const expected = output(model);
    const actual = board.frames;
    const start = actual.findIndex(audible) - expected.findIndex(audible);
    assert(start >= 0 && actual.length >= start + expected.length);
    assert(Math.abs(actual.length - (board.ns - startNs) * 32000 * repeat / 1e9) <= 1, 'audio rate');
    for (let i = 0; i < expected.length; ++i) {
        assert.deepEqual(actual[start + i], expected[i], model + ' frame ' + i);
    }
    assert(board.dispatches > dispatches && board.minFill > 0);
    assert.deepEqual(board.captured(), [0x1FF, 0x13F, 0xC1, 0, 0x91, 60, 0xF8, 100]);
    console.log(model, expected.length, 'output frames matched, minimum DMA lead', board.minFill);
}

/* Roland DT1 assignment. A bad checksum must leave channel 1 silent. */
board.modeRequest(12);
const assign = [0xF0, 0x41, 16, 0x16, 0x12, 0x10, 0, 13, 0];
board.sendMidi(...assign, 98, 0xF7, 0x90, 60, 100);
board.run(8e6);
board.frames = [];
board.run(5e6);
assert(!board.frames.some(audible));
board.sendMidi(...assign, 99, 0xF7, 0x90, 60, 0, 60, 100);
board.run(12e6);
assert(board.frames.some(audible), 'DT1 and running status');
assert.equal(board.pending, 0);

/* A fast bank dump during a full 32-partial attack used to overrun the receive queue. */
board.modeRequest(12);
board.sendMidi(0xC1, 39);
board.run(1e6);
board.sendMidi(0x91, ...Array.from({ length: 32 }, (_, i) => [46 + i, 112]).flat());
board.run(4e6);
const bank = new Uint8Array(16384).fill(125);
board.minFill = Infinity;
board.ioNs = 350;
board.sendMidi(0xF0, 0x41, 16, 0x16, 0x12, 8, 0, 0, ...bank, 120, 0xF7);
board.ioNs = 1000;
for (let ms = 0; board.pending && ms < 1000; ++ms) board.run(1e6);
board.run(1e6);
assert(board.minFill > 0, 'DMA underrun during bank write');
assert.equal(board.pending, 0);
const user = board.symbols.la + 4; // The first field of LaEngine is the bank pointer.
for (let slot = 0; slot < 64; ++slot) {
    assert.equal(board.mcu.readUint8(user + slot * 256), 125);
    assert.equal(board.mcu.readUint8(user + slot * 256 + 12), 15, 'partial mask clamp');
}
board.sendMidi(0xF0, 0x41, 16, 0x16, 0x12, 8, 0, 0, 1, 0, 0xF7);
board.run(2e6);
assert.equal(board.mcu.readUint8(user), 125, 'checksum error changed bank M');
assert(board.stackLow[0] > 0x20041000 && board.stackLow[1] > 0x20040000);
/* Repeated FLASH requests must work after a rejected page. */
const installed = board.mcu.flash.slice(0, 65536);
const update = new Updater(board);
assert.equal(update.page(0, bank.subarray(0, 128)), 0x5A);
assert.equal(update.page(2, bank.subarray(0, 128)), 0xE3);
update.send('GO');
assert.equal(update.receive(), 0xE3);
const retry = new Updater(board);
retry.send('GO');
assert.equal(retry.receive(), 0xE3);
assert.deepEqual(board.mcu.flash.subarray(0, 65536), installed);
board.run(4e6);
board.sendMidi(0x91, 60, 100);
board.frames = [];
board.run(12e6);
assert(board.frames.some(audible), 'no audio after failed update');
assert.equal(failures, 0);
const stack = [0x20042000 - board.stackLow[0], 0x20041000 - board.stackLow[1]];

/* A DOS update alone cannot install the sample bank. */
const bare = Buffer.alloc(2 << 20, 0xFF);
board.firmware.copy(bare);
board.start(bare);
assert.equal(board.features(), 0xBFFF4000);
board.modeRequest(11);
board.frames = [];
board.sendMidi(0x91, 60, 100);
board.run(8e6);
assert.equal(board.word('la'), 0);
assert(board.frames.length > 0 && !board.frames.some(audible), 'uninitialized flash produced audio');
console.log('PASS', board.name, board.mcu.clkSys / 1e6, 'MHz, stack use', ...stack);
