/* Compare the linked Thumb kernels in rp2040js. The model omits XIP and bus stalls. */
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { RP2040 } from 'rp2040js';

const file = 'build/la-dev/kernels';
const lines = execFileSync('arm-none-eabi-nm', [file + '.elf'], { encoding: 'utf8' }).trim().split(/\r?\n/);
const symbols = Object.fromEntries(lines.map(s => s.split(/\s+/)).map(([addr, , name]) => [name, parseInt(addr, 16)]));
const cpu = new RP2040();
const {core, sram} = cpu;
const base = 0x20000000, state = 0x20000, input = 0x21000, output = 0x23000, stop = base + 0x3fff0;
sram.set(readFileSync(file + '.bin'));
let seed = 11;
for (let i = 0; i < 4096; i++) {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    sram[input + i] = seed >>> 24;
}
const initial = sram.slice(input, input + 4096);

function measure(fn, n, config, args) {
    // The reverb kernels also update their delay lines.
    sram.set(initial, input);
    sram.set(initial, state);
    let cycles = 0, instructions = 0;
    for (let i = 0; i < 256; ++i) {
        sram.set(new Uint8Array(new Int32Array(config(i)).buffer), state);
        sram.set(sram.subarray(input + i, input + i + 8 * n), output);
        core.registers.set(args);
        core.SP = base + 0x42000;
        core.LR = stop | 1;
        core.PC = symbols[fn];
        while (core.PC !== stop) {
            cycles += core.executeInstruction();
            if (++instructions > 10000000) throw Error(fn + ' failed to return');
        }
    }
    return [instructions, cycles].map(x => (x / (256 * n)).toFixed(1)).join(' / ');
}

function compare(name, fn, n, config, args) {
    const ref = measure('ref_' + fn, n, config, args);
    const asm = measure('la_' + fn, n, config, args);
    console.log(name.padEnd(20), ref.padStart(16), asm.padStart(16));
}
console.log('Instructions / modeled cycles per frame, Arm GCC -O3 vs Thumb');
const params = [base + state, base + output, 10];
const osc = i => [i * 4079, 14000, (48 + i % 128) << 18, -821];
compare('PCM interpolated', 'pcm_run', 10, i =>
    [i * 2047, 307, (i % 128) << 18, 721, 0, 0, 2048 << 8, 1, 1], [...params, base + input]);
compare('PCM ring slave', 'pcm_run', 10, i =>
    [i * 2047, 307, (i % 128) << 18, 721, 0, 0, 2048 << 8, 1, 0], [...params, base + input]);
compare('Square, static TVF', 'synth_run', 10, i =>
    [...osc(i), 115 << 18, 0, 4096, 524288, 0, 24576, 32, 0], params);
compare('Saw, moving TVF', 'synth_run', 10, i =>
    [...osc(i), 166 << 18, 7232, 21247, 1683200, 2816, 12288, 12, 1], params);
compare('Ring', 'ring', 32, () => [], [base + output, base + input, 32, 1]);
compare('Stereo mix', 'mix', 32, () => [], [base + output, base + input, 4096 | (4096 << 16), 32]);
compare('Reverb allpass', 'allpass', 32, () => [], [base + output, base + input, 32]);
compare('Reverb comb', 'comb', 32, i => [
    base + state + 32, base + state + 32, base + state + 30, i, 96, 120, i % 3
], [base + state, base + input, base + output, 32]);
