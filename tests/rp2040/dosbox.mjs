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
import { copyFileSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:net';
import { join, resolve } from 'node:path';
import { Board, TONES, check, failures, near, pitch } from './board.mjs';

const [bootrom, dosbox, jemm, buildDir = 'build/rp2040/rp2040'] = process.argv.slice(2);
const sources = import.meta.dirname;
const roland = existsSync(join(buildDir, 'roland.bin'));
const work = resolve(roland ? 'build/roland-dosbox' : 'build/rp2040-dosbox');
const driveC = join(work, 'c');
const Device = roland ? (await import('../roland/dual.mjs')).RolandBoard : Board;
const board = new Device(bootrom, buildDir);
const note = [0x1FF, 0x13F, 0xC1, 0, 0x91, 60, 100];
const tests = roland ? { MT32: { mode: 11, words: note }, CM32L: { mode: 12, words: note } } : TONES;
const filename = board.name + '.BIN';
/* A new image with a different size: the firmware and 300 more bytes. */
const image = Buffer.concat([board.firmware, Buffer.alloc(300, 0xA5)]);

/* The sound card port for each captured word. The resident drivers must give back the same words. */
const cardWrites = {
    OPL2: (words) => words.map((word) => [0x388 + (word >> 8), word & 0xFF]),
    OPL3: (words) => words.map((word, i) => [0x388 + (words[i & ~1] >> 8) + (i & 1), word & 0xFF]),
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
    writeFileSync(join(driveC, filename), image);
    for (const name of ['JEMM386.EXE', 'JLOAD.EXE', 'QPIEMU.DLL']) { copyFileSync(join(jemm, name), join(driveC, name)); }
    assemble(join(sources, 'mpu401.asm'), 'MPUTEST.COM');
    for (const [name, { words }] of Object.entries(tests)) {
        const source = join(work, name + '.asm');
        writeFileSync(source, player(cardWrites[roland ? 'MIDI' : name](words)));
        assemble(source, 'P' + name + '.COM');
    }
    const commands = [
        'SND2LPT LIST',
        'SND2LPT DIAG',
        ...(roland ? [] : ['COVOX', 'STEREO', 'FTL', 'DSS']).map((name) => 'SND2LPT ' + name),
        'SND2LPT FLASH ' + filename,
        'JEMM386 LOAD NOVMW',
        'JLOAD QPIEMU.DLL',
        ...Object.keys(tests).flatMap(name => [
            'SND2LPT ' + name,
            ...(name === (roland ? 'MT32' : 'OPL2') ? [roland ? 'SND2LPT MIDI' : 'SND2LPT MT32'] : []),
            ...(roland || name === 'MIDI' ? ['MPUTEST'] : []),
            'P' + name, 'SND2LPT UNLOAD'
        ])
    ];
    writeFileSync(join(work, 'test.conf'), [
        '[dosbox]', 'memsize=16', '[cpu]', 'core=normal', 'cputype=pentium', 'cycles=fixed 20000',
        '[dos]', 'ems=false', 'lfn=false', '[sblaster]', 'sbtype=none', 'oplmode=none', '[parallel]', 'parallel1=reallpt realbase:378',
        '[autoexec]', 'mount c "' + driveC + '"', 'c:', ...commands.map((command) => command + ' >> OUTPUT.TXT'), 'exit'
    ].join('\n'));
}

const visits = [{ mode: board.mode, words: [], frames: board.frames }];

function access(op, port, value, idleUs) {
    board.frames = board.frames.slice(-2400); /* A new array, so the previous visit keeps its last sound. */
    /* These DOS programs wait only for 55 ms timer ticks. A shorter gap is a delay of the host PC. */
    if (idleUs > 20000) { board.run(idleUs * 1000); }
    let reply = 0xFF;
    if (op === 'W' && (port === 0x378 || port === 0x37A)) { board.outb(port - 0x378, value); }
    if (op === 'R' && port === 0x379) { reply = board.status(); }

    const mode = board.mode;
    if (mode !== null && mode !== visits.at(-1).mode) {
        board.captured();
        visits.push({ mode, words: [] });
    }
    const visit = visits.at(-1);
    visit.words.push(...board.captured());
    visit.frames = board.frames;
    return reply;
}

function verify() {
    const output = readFileSync(join(driveC, 'OUTPUT.TXT'), 'latin1');
    check('listed modes', output.split('[available]').length - 1, roland ? 2 : 11);
    check('blocked modes including one request', output.split('[requires different firmware]').length - 1, roland ? 12 : 3);
    check('DIAG', output.includes('PASS: 12 inputs and 3 status connections responded.'), true);
    check('modes', visits.map((visit) => visit.mode), roland ? [12, 11, 12] :
        [4, 0, 1, 2, 3, ...Object.values(TONES).map((t) => t.mode)]);
    check('update', output.includes('Loader accepted the restart command.'), true);
    check('new image in flash', Buffer.compare(image, board.mcu.flash.slice(0, image.length)), 0);
    if (board.bank) check('unchanged bank', board.bank.compare(board.mcu.flash, 65536, 65536 + board.bank.length), 0);
    check('MPU-401 timing and IRQ 9', output.split('PASS MPU-401').length - 1, roland ? 2 : 1);
    check('drivers unloaded', output.split('SND2LPT TSR unloaded.').length - 1, Object.keys(tests).length);
    for (const [name, { mode, words, pitch: expected }] of Object.entries(tests)) {
        const visit = visits.findLast((v) => v.mode === mode);
        check(name + ' words', visit?.words.join().includes(words.join()), true);
        if (roland || name === 'MIDI') {
            const timed = [0x1FF, 0xC1, 0, 0x91, 60, 100, 0x13F];
            check(name + ' timed MIDI words', visit?.words.join().includes(timed.join()), true);
        }
        if (roland) {
            check(name + ' audio', visit?.frames.some(([l, r]) => Math.abs(l) > 50 && Math.abs(r) > 50), true);
            continue;
        }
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
