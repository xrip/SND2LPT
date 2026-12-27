/* Time non-idle polls in the linked firmware. Use the same build directory as bus.mjs. */
import assert from 'node:assert/strict';
import { Board, failures } from './board.mjs';
import { missCycles, watchSamples } from './flash.mjs';

const [bootrom, build = 'build/rp2040/rp2040'] = process.argv.slice(2);
const board = new Board(bootrom, build);
const { mcu, symbols } = board;
const { core } = mcu;
assert.equal(mcu.clkSys, 153600000);
assert(!symbols.la_render && !failures);
core.PM = true;
core.SP = 0x20042000;
const stop = 0x20040000;

function call(name, arg = 0) {
    core.PC = symbols[name];
    core.LR = stop | 1;
    core.registers[0] = arg;
    const start = core.cycles;
    while (core.PC !== stop) {
        core.executeInstruction();
        if (core.cycles - start > 2e6) throw Error(name + ' did not return');
    }
    assert.equal(core.SP, 0x20042000);
    return core.cycles - start;
}

// DMA and PIO stay still between calls. Present a full ring for configuration
// and a drained ring for each timed poll. This excludes idle spins and LPT traffic.
const tail = ((mcu.dma.channels[0].readAddr + mcu.dma.channels[1].readAddr) >>> 2) & 255;
const sampler = mcu.pio[0].machines[1].rxFIFO;
let misses = 0;
if (symbols.gm_bank_blob) watchSamples(mcu, () => ++misses);
function measure(label, mode, rate, commands = []) {
    call('vox_device_select', mode);
    assert.equal(board.mode, mode);
    while (!sampler.empty) sampler.pull();
    mcu.writeUint32(symbols.g_audio_head, (tail - 1) & 255);
    for (let i = 0; i < commands.length; i += 16) {
        let next = board.word('g_cmd_head');
        for (const word of commands.slice(i, i + 16)) {
            mcu.writeUint16(symbols.g_cmd_fifo + next * 2, word);
            next = (next + 1) & 255;
        }
        mcu.writeUint32(symbols.g_cmd_head, next);
        call('vox_device_poll');
        assert.equal(board.word('g_cmd_tail'), next);
    }
    const batch = [4, 7, 10].includes(mode) ? 16 : 1;
    const frames = rate * 32 / 1000;
    const expected = (tail + 96000 / rate * batch) & 255;
    const samples = new Set();
    let total = 0, peak = 0;
    misses = 0;
    for (let frame = 0; frame < frames; frame += batch) {
        mcu.writeUint32(symbols.g_audio_head, tail);
        if (mode < 4) {
            const sample = (frame * 73) & 255;
            sampler.push(sample * 0x01010100);
            if (mode === 1) {
                mcu.writeUint8(symbols.g_stereo_l, sample);
                mcu.writeUint8(symbols.g_stereo_r, 255 - sample);
            }
            if (mode === 3) {
                const t = board.word('g_dss_tail');
                mcu.writeUint8(symbols.g_dss_fifo + (t & 15), sample);
                mcu.writeUint32(symbols.g_dss_head, t + 1);
            }
        }
        const cycles = call('vox_device_poll');
        assert.equal(board.word('g_audio_head'), expected, label);
        samples.add(mcu.readUint32(symbols.g_audio + tail * 4));
        peak = Math.max(peak, cycles);
        total += cycles;
    }
    assert(samples.size > 1, label + ' has no signal');
    if (mode === 7) {
        // The sine synth stores its mask after 24 voices and 16 channel records.
        const mask = symbols.g_active_mask ?? symbols.g_synth + 24 * 32 + 16 * 8;
        assert.equal(mcu.readUint32(mask), 0xFFFFFF, 'expected 24 active MIDI voices');
    }
    const free = (mhz, div) => {
        const cost = (total + misses * missCycles(div)) / frames;
        return (100 * (1 - cost * rate / (mhz * 1e6))).toFixed(1) + '%';
    };
    console.log(label.padEnd(22), rate, (total / frames).toFixed(1), (peak / batch).toFixed(1),
                misses, free(153.6, mcu.readUint32(0x18000014)), free(250, 4), free(400, 6));
}

// Bit 8 is STROBE. Bit 9 selects the second chip or FM register bank.
function fm(opl3, pairs = 0, rhythm = false) {
    const words = [];
    const write = (reg, value) => words.push(((reg & 256) << 1) | (reg & 255), 256 | value);
    if (opl3) { write(0x105, 1); write(0x104, pairs); }
    else write(1, 32);
    for (let i = 0; i < (opl3 ? 18 : 9); ++i) {
        const ch = i % 9, bank = i < 9 ? 0 : 256;
        const slot = bank + Math.floor(ch / 3) * 8 + ch % 3;
        for (const op of [slot, slot + 3]) {
            write(0x20 + op, 0xE1);
            write(0x40 + op, 12);
            write(0x60 + op, 0xF1);
            write(0x80 + op, 0x1F);
            write(0xE0 + op, opl3 ? ch % 8 : 2);
        }
        write(bank + 0xC0 + ch, (bank ? 0x10 : 0x20) | 10);
        write(bank + 0xA0 + ch, 0x44 + i * 5);
        write(bank + 0xB0 + ch, 0x32);
    }
    if (rhythm) write(0xBD, 0xFF);
    return words;
}

function cms() {
    const words = [];
    for (const chip of [0, 512]) {
        const write = (reg, value) => words.push(chip | 256 | reg, chip | value);
        write(28, 2);
        write(28, 1);
        for (let ch = 0; ch < 6; ++ch) {
            write(ch, 0x78);
            write(8 + ch, 98 + 18 * ch);
        }
        for (let r = 16; r < 19; ++r) write(r, 0x77);
        write(20, 63);
        write(21, 63);
        write(24, 0x9A);
        write(25, 0x9A);
    }
    return words;
}

function ay(expanded) {
    const words = [];
    for (const chip of [0, 512]) {
        const write = (reg, value) => words.push(chip | reg, chip | 256 | value);
        write(13, expanded ? 0xAA : 10);
        for (let ch = 0; ch < 3; ++ch) {
            write(ch * 2, 40 + ch * 29);
            write(8 + ch, expanded ? 32 : 16);
        }
        write(6, 3);
        write(11, 5);
        if (expanded) {
            write(13, 0xBA);
            write(0, 3);
            write(2, 7);
            write(4, 10);
            write(5, 10);
        }
    }
    return words;
}

function sid() {
    const words = [];
    const write = (reg, value) => words.push(reg, 256 | value);
    for (let ch = 0; ch < 3; ++ch) {
        write(ch * 7, 42);
        write(ch * 7 + 1, 28 + ch * 10);
        write(ch * 7 + 6, 0xF0);
        write(ch * 7 + 4, [0x17, 0x23, 0x81][ch]);
    }
    write(22, 96);
    write(23, 0xF7);
    write(24, 0x1F);
    return words;
}

function midi(drums) {
    const words = [];
    const programs = [0, 4, 16, 24, 40, 48, 56, 73];
    for (const [ch, program] of programs.entries()) {
        words.push(0xC0 | ch, program, 0xB0 | ch, 10, 8 + ch * 16, 0x90 | ch);
        for (let i = 0; i < (drums && ch < 4 ? 2 : 3); ++i) words.push(43 + ch + 9 * i, 87);
    }
    if (drums) words.push(0x99, 36, 100, 38, 100, 46, 100, 49, 100);
    return words;
}

console.log(board.name, 'Hz, mean/peak CPU cycles per frame, XIP misses, free at 153.6/250/400 MHz');
if (!symbols.gm_bank_blob) {
    measure('Covox', 0, 96000);
    measure('Stereo-on-1', 1, 96000);
    measure('FTL', 2, 96000);
    measure('DSS', 3, 96000);
    measure('Tandy 4', 5, 48000, [0x8E, 15, 0x91, 0xA8, 10, 0xB2, 0xC3, 8, 0xD2, 0xE7, 0xF3]);
    measure('CMS 12', 6, 48000, cms());
    measure('Dual AY compat', 9, 32000, ay(false));
    measure('Dual AY expanded', 9, 32000, ay(true));
    measure('SID 3 + filter', 8, 32000, sid());
    measure('OPL2 9', 4, 32000, fm(false));
    measure('OPL3 18 x 2', 10, 32000, fm(true));
    measure('OPL3 6 x 4 + 6 x 2', 10, 32000, fm(true, 63));
    measure('OPL3 6 x 4 + rhythm', 10, 32000, fm(true, 63, true));
}
const engine = symbols.gm_bank_blob ? 'GM.DLS' : 'Sine';
measure(engine + ' 24', 7, 24000, midi(false));
measure(engine + ' 20 + 4 drums', 7, 24000, midi(true));
