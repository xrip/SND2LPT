/* Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru) */
/*
 * Runs SND2LPT.COM in DOSBox-X with LPT1 connected to the RP2040 firmware in rp2040js.
 * Checks DIAG, all mode commands, the firmware update, and sound card writes through the resident drivers.
 *
 * Usage: node tests/rp2040/dosbox.mjs <bootrom.bin> <dosbox-x.exe> <JEMM directory> [build directory]
 * Needs 64-bit Windows, nasm, a 64-bit MinGW gcc, the items for bus.mjs, and JEMM386 with QPIEMU from
 * https://github.com/Baron-von-Riedesel/Jemm/releases
 */
import { execFileSync, spawn } from 'node:child_process';
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:net';
import { join, resolve } from 'node:path';
import { Board, TONES, check, failures, near, pitch } from './board.mjs';

const [bootrom, dosbox, jemm, buildDir = 'build/rp2040/rp2040'] = process.argv.slice(2);
const sources = import.meta.dirname;
const work = resolve('build/rp2040-dosbox');
const driveC = join(work, 'c');
/* A new image with a different size: the firmware and 300 more bytes. */
const image = Buffer.concat([readFileSync(buildDir + '/RP2040.bin'), Buffer.alloc(300, 0xA5)]);

/* The sound card port for each captured word. The resident drivers must give back the same words. */
const cardWrites = {
    OPL2: (words) => words.map((word) => [0x388 + (word >> 8), word & 0xFF]),
    TND: (words) => words.map((word) => [0xC0, word & 0xFF]),
    CMS: (words) => words.map((word) => [0x220 + (word >> 8), word & 0xFF]),
    MIDI: (words) => words.map((word) => [0x330 + (word >> 8), word & 0xFF]),
    SID: (words) => words.flatMap((word, i) => (i & 1 ? [[0x280 + words[i - 1], word & 0xFF]] : [])),
    AY: (words) => words.map((word) => [0x220 + (word >> 8), word & 0xFF])
};

/* Writes the tone, waits four timer ticks and reads the LPT status to bring the board up to date. */
const player = (writes) => `
        org 0x100
        mov si, writes
        mov cx, ${writes.length}
.next:  lodsw
        mov dx, ax
        lodsb
        out dx, al
        loop .next
        push ds
        mov ds, cx
        mov cx, 4
.tick:  mov ax, [0x46C]
.wait:  cmp ax, [0x46C]
        je .wait
        loop .tick
        pop ds
        mov dx, 0x379
        in al, dx
        ret
writes:
${writes.map(([port, value]) => `        dw ${port}\n        db ${value}`).join('\n')}
`;

function assemble(source, name) { execFileSync('nasm', ['-f', 'bin', '-o', join(driveC, name), source]); }

function prepare() {
    rmSync(work, { recursive: true, force: true });
    mkdirSync(driveC, { recursive: true });
    copyFileSync(dosbox, join(work, 'dosbox-x.exe')); /* It loads the DLL from its own directory. */
    execFileSync('gcc', ['-shared', '-static', '-O2', '-Wall', '-o', join(work, 'inpoutx64.dll'), join(sources, 'inpoutx64.c'), '-lws2_32']);
    copyFileSync('dos/SND2LPT.COM', join(driveC, 'SND2LPT.COM'));
    writeFileSync(join(driveC, 'RP2040.BIN'), image);
    for (const name of ['JEMM386.EXE', 'JLOAD.EXE', 'QPIEMU.DLL']) { copyFileSync(join(jemm, name), join(driveC, name)); }
    assemble(join(sources, 'qemmdev.asm'), 'QEMMDEV.COM');
    for (const [name, { words }] of Object.entries(TONES)) {
        const source = join(work, name + '.asm');
        writeFileSync(source, player(cardWrites[name](words)));
        assemble(source, 'PLAY' + name + '.COM');
    }
    const commands = [
        'SND2LPT DIAG',
        ...['COVOX', 'STEREO', 'FTL', 'DSS'].map((name) => 'SND2LPT ' + name),
        'SND2LPT FLASH RP2040.BIN',
        'JEMM386 LOAD NOVMW',
        'JLOAD QPIEMU.DLL',
        'QEMMDEV',
        ...Object.keys(TONES).flatMap((name) => ['SND2LPT ' + name, 'PLAY' + name, 'SND2LPT UNLOAD'])
    ];
    writeFileSync(join(work, 'test.conf'), [
        '[dosbox]', 'memsize=16', '[cpu]', 'core=normal', 'cputype=pentium', 'cycles=fixed 20000',
        '[dos]', 'ems=false', '[sblaster]', 'sbtype=none', 'oplmode=none', '[parallel]', 'parallel1=reallpt realbase:378',
        '[autoexec]', 'mount c "' + driveC + '"', 'c:', ...commands.map((command) => command + ' >> OUTPUT.TXT'), 'exit'
    ].join('\n'));
}

const board = new Board(bootrom, buildDir);
const visits = [{ mode: board.mode, words: [], frames: board.frames }];

function access(op, port, value, idleUs) {
    board.frames = board.frames.slice(-2400); /* A new array, so the previous visit keeps its last sound. */
    /* These DOS programs wait only for 55 ms timer ticks. A shorter gap is a delay of the host PC. */
    if (idleUs > 20000) { board.run(idleUs * 1000); }
    let reply = 0xFF;
    if (op === 'W' && (port === 0x378 || port === 0x37A)) { board.outb(port - 0x378, value); }
    if (op === 'R' && port === 0x379) { reply = board.status(); }

    if (board.mode !== visits.at(-1).mode) {
        board.captured();
        visits.push({ mode: board.mode, words: [] });
    }
    const visit = visits.at(-1);
    visit.words.push(...board.captured());
    visit.frames = board.frames;
    return reply;
}

function verify() {
    const output = readFileSync(join(driveC, 'OUTPUT.TXT'), 'latin1');
    check('DIAG', output.includes('PASS: 12 inputs and 3 status connections responded.'), true);
    check('modes', visits.map((visit) => visit.mode), [4, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9]);
    check('update', output.includes('Loader accepted the restart command.'), true);
    check('new image in flash', Buffer.compare(image, board.mcu.flash.slice(0, image.length)), 0);
    check('drivers unloaded', output.split('SND2LPT TSR unloaded.').length - 1, Object.keys(TONES).length);
    for (const [name, { mode, words, pitch: expected }] of Object.entries(TONES)) {
        const visit = visits.findLast((v) => v.mode === mode);
        check(name + ' words', visit?.words.join().includes(words.join()), true);
        check(name + ' left pitch', pitch(visit?.frames ?? [], 0), near(expected[0], 2));
        check(name + ' right pitch', pitch(visit?.frames ?? [], 1), near(expected[1], 2));
    }
    console.log(failures ? output : 'PASS dosbox');
    process.exit(failures ? 1 : 0);
}

prepare();
const server = createServer((socket) => {
    socket.setNoDelay(true);
    socket.on('error', () => {}); /* DOSBox-X closes the connection when it exits. */
    socket.on('data', (m) => {    /* The DLL waits for each reply, so one chunk is one message. */
        socket.write(Uint8Array.of(access(String.fromCharCode(m[0]), m.readUInt16LE(1), m[3], m.readUInt32LE(4))));
    });
}).listen(0, '127.0.0.1', () => {
    spawn(join(work, 'dosbox-x.exe'), ['-conf', 'test.conf', '-fastlaunch', '-nogui', '-nomenu', '-exit'],
        { cwd: work, stdio: 'ignore', env: { ...process.env, LPT_BOARD_PORT: server.address().port } }).on('exit', verify);
});
