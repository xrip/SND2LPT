/* Drive both cores in the linked image. Estimate XIP stalls in the direct render tests. */
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { RolandBoard } from './dual.mjs';
import { missCycles, watchSamples } from '../rp2040/flash.mjs';

const [bootrom, build = 'build/rp2040-roland/rp2040'] = process.argv.slice(2);
const board = new RolandBoard(bootrom, build);
for (const [program, notes] of [[0, 8], [10, 16], [26, 16], [39, 32], [47, 16], [81, 32], [85, 16]]) {
    board.modeRequest(12);
    board.sendMidi(0xC1, program);
    board.run(2e6);
    board.runs = [];
    board.minFill = Infinity;
    board.sendMidi(0x91, ...Array.from({ length: notes }, (_, i) => [46 + i, 112]).flat());
    board.run(170e6);
    console.log('CM32L', program, 'min DMA lead', board.minFill, 'peak render cycles', Math.max(...board.runs));
    assert(board.minFill > 0 && board.runs.length >= 168, 'DMA starvation on program ' + program);
}

const { mcu, cores: [cpu, worker], symbols } = board;
const budget = mcu.clkSys / 1000;
const free = cycles => (100 * (1 - cycles / budget)).toFixed(1) + '%';
const divider = mcu.readUint32(0x18000014); // SSI_BAUDR
console.log('Image', board.name, mcu.clkSys / 1e6, 'MHz, flash divider', divider);
while (!worker.waiting || board.startCycle) board.stepCores();
cpu.PM = true;
cpu.waiting = false;
cpu.SP = 0x20042000;
const stop = 0x20040000;
const buf = symbols.__bss_end__; // The first 1 KiB of unused SRAM holds the output.

function call(name, ...args) {
    const begin = board.cycle;
    cpu.registers.set(args);
    cpu.PC = symbols[name];
    cpu.LR = stop | 1;
    while (cpu.PC !== stop) {
        board.cycle += board.stepCores();
        if (board.cycle - begin > 8e6) throw Error(name + ' did not return');
    }
    assert.equal(cpu.SP, 0x20042000);
    return board.cycle - begin;
}

function send(...data) {
    for (const byte of data) call('la_midi', byte);
}

// Both cores and XIP_STREAM share the QSPI flash port.
// RP2040 gives XIP cache fills priority over XIP_STREAM (datasheet 2.6.3.4).
board.xipStream.firstCycles = missCycles(divider);
board.xipStream.wordCycles = 8 * divider;
watchSamples(mcu, () => {
    const s = board.xipStream;
    const now = board.cycle + (mcu.core === worker ? board.lead : 0);
    const inFlight = s.ctr > 0 && s.nextCycle > now && s.nextCycle - now <= s.wordCycles ? s.nextCycle : board.flashReady;
    board.flashReady = Math.max(inFlight, now) + missCycles(divider);
    mcu.core.cycles += board.flashReady - now;
    if (s.ctr > 0) s.nextCycle = Math.max(s.nextCycle, board.flashReady) + s.firstCycles;
});

const mean = xs => Math.round(xs.reduce((a, b) => a + b) / xs.length);
// Reproduce the 32 looping waves of the high-pitch test on the board.
function pcmStress(index) {
    const waves = [
        59, 61, 24, 37, 43, 49, 51, 127, 75, 125, 77, 78, 79, 81, 82, 83,
        84, 85, 86, 87, 88, 121, 90, 120, 92, 122, 94, 95, 96, 97, 98, 99
    ];
    call('la_reset', index);
    const data = [4, 0, 0];
    const source = symbols.la_banks + index * 51684 + 2532 + 46 * 256;
    for (let part = 0; part < 8; ++part) {
        send(0xC1 + part, 46);
        const patch = Array.from({ length: 246 }, (_, i) => mcu.readUint8(source + i));
        patch[10] = patch[11] = 5; // Two PCM pairs
        patch[12] = 15;
        for (let j = 0; j < 4; ++j) {
            const p = 14 + j * 58, k = part * 4 + j;
            patch.copyWithin(p, 14, 72);
            patch[p] = 84;
            patch[p + 1] = 42 + k % 16;
            patch[p + 2] = 11;
            patch[p + 5] = waves[k];
        }
        data.push(...patch);
    }
    send(0xF0, 0x41, 16, 0x16, 0x12, ...data, -data.reduce((a, b) => a + b) & 127, 0xF7);
    for (let part = 0; part < 8; ++part) send(0x91 + part, 60, 112);
    call('la_render', buf, 64);
    let hash = 0;
    const costs = Array.from({ length: 256 }, () => {
        const cost = call('la_render', buf, 32);
        for (let i = 0; i < 64; ++i) hash = (31 * hash + mcu.readUint16(buf + 2 * i)) >>> 0;
        return cost;
    });
    assert.equal(hash, [0x7DAA6980, 0x6D1C928A][index], '32-wave checksum');
    console.log('PCM stress mean', mean(costs), 'peak', Math.max(...costs), 'headroom', free(Math.max(...costs)));
}

for (const [index, model] of ['MT32', 'CM32L'].entries()) {
    const attacks = readFileSync('build/la-dev/' + model + '-attacks.raw');
    const offset = buf - 0x20000000;
    for (let i = 0; i < 128 + 85; ++i) {
        call('la_reset', index);
        send(0xF0, 0x41, 16, 0x16, 0x12, 16, 0, 2, 0, 0, 110, 0xF7);
        if (i < 128) send(0xC1, i, 0x91, 60, 100);
        else send(0x99, 24 + i - 128, 100);
        call('la_render', buf, 256);
        const match = attacks.compare(mcu.sram, offset, offset + 1024, i * 1024, (i + 1) * 1024);
        assert.equal(match, 0, model + ' attack ' + i);
    }
    console.log(model, '213 attacks matched the reference in Thumb code');
    const results = [];
    const output = [];
    for (let program = 0; program < 128; ++program) {
        const mask = mcu.readUint8(symbols.la_banks + 51684 * index + 2532 + program * 256 + 12);
        let partials = 0;
        for (let m = mask; m; m &= m - 1) ++partials;
        assert(partials > 0 && partials <= 4);
        call('la_reset', index);
        send(0xC1, program);
        for (let n = 0; n < Math.floor(32 / partials); ++n) send(0x91, 46 + n, 112);
        const costs = Array.from({ length: 32 }, () => {
            const cycles = call('la_render', buf, 32);
            output.push(call('audio_write_block', buf));
            return cycles;
        });
        results.push({ program, avg: mean(costs), peak: Math.max(...costs) });
    }
    const slowest = results.sort((a, b) => b.avg - a.avg)[0];
    console.log(model, 'cycles per 32 stereo frames, 30 to 32 partials, reverb on');
    const avg = mean(results.map(r => r.avg)), peak = Math.max(...results.map(r => r.peak));
    console.log('mean', avg, 'worst mean', slowest.avg, 'program', slowest.program, 'peak', peak);
    console.log('audio write cycles, mean', mean(output), 'peak', Math.max(...output));
    console.log('Render headroom at mean/peak', free(avg), free(peak));
    pcmStress(index);
}

call('la_reset', 1);
send(0xF0, 0x41, 16, 0x16, 0x12, 8, 0, 0);
let worst = 0;
for (let i = 0; i < 16384; ++i) worst = Math.max(worst, call('la_midi', 125));
send(120);
const commit = call('la_midi', 0xF7);
console.log('Bank M cycles, maximum per data byte', worst, 'end of upload', commit);
assert(commit < 128000, 'bank commit exceeds 1 ms at 128 MHz');
