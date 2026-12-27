/* The second Cortex-M0+ shares SRAM, flash and peripherals with the first.
 * rp2040js has one CPU. Supply the second SIO divider and inter-core FIFOs here. */
import assert from 'node:assert/strict';
import { Board } from '../rp2040/board.mjs';

export class RolandBoard extends Board {
    initCores() {
        const { mcu } = this;
        /* rp2040js reads all ones from VREG. Use the reset value so the SDK
         * writes the requested voltage before it selects the system PLL. */
        const regulator = mcu.peripherals[0x40064];
        let vreg = 0xB1;
        regulator.readUint32 = offset => offset === 0 ? vreg : 0;
        regulator.writeUint32 = (offset, value) => { if (offset === 0) vreg = value; };
        /* Emulate RP2040 XIP_CTRL (0x14000000) and XIP_AUX (0x50400000) streaming FIFO. */
        const rawFlash = new DataView(mcu.flash.buffer, mcu.flash.byteOffset, mcu.flash.byteLength);
        this.xipStream = { addr: 0, ctr: 0, nextCycle: 0, firstCycles: 0, wordCycles: 0 };
        this.flashReady = 0;
        mcu.peripherals[0x14000] = {
            readUint32: (offset) => {
                if (offset === 0x08) return this.xipStream.ctr === 0 ? 2 : 0; // STAT: FIFO_EMPTY
                if (offset === 0x14) return 0x10000000 | this.xipStream.addr;
                if (offset === 0x18) return this.xipStream.ctr;
                if (offset === 0x1c) return mcu.peripherals[0x50400].readUint32();
                return 0;
            },
            writeUint32Atomic: (offset, value) => {
                if (offset === 0x14) this.xipStream.addr = value & 0x00fffffc;
                if (offset === 0x18) {
                    this.xipStream.ctr = value >>> 0;
                    if (this.xipStream.ctr > 0) {
                        this.xipStream.nextCycle = Math.max(this.cycle, this.flashReady) + this.xipStream.firstCycles;
                    }
                }
            },
        };
        mcu.peripherals[0x50400] = {
            readUint32: () => {
                if (!this.xipStream.ctr) return 0;
                const word = rawFlash.getUint32(this.xipStream.addr, true);
                this.xipStream.addr = (this.xipStream.addr + 4) & 0x00fffffc;
                --this.xipStream.ctr;
                return word;
            },
            writeUint32Atomic: () => {},
        };
        const cores = [mcu.core, new mcu.core.constructor(mcu)];
        const ios = [mcu.sio, new mcu.sio.constructor(mcu)];
        const queues = [[], []], launch = [];
        this.cores = cores;
        this.ios = ios;
        this.launched = false;
        this.lead = 0;
        this.dispatches = 0;
        this.runs = [];
        this.startCycle = 0;
        this.endPC = 0;
        this.stackLow = [0x20042000, 0x20041000];
        Object.defineProperty(mcu.gpio[11], 'inputValue', { get: () => !!(this.inputs & (1 << 11)) });
        // Record the S2P words before the firmware filters commands and real-time bytes.
        this.received = [];
        this.totalWords = 0;
        const capture = mcu.pio[1].machines[0];
        const readFIFO = capture.readFIFO.bind(capture);
        capture.readFIFO = () => {
            const word = readFIFO();
            ++this.totalWords;
            this.received.push(word & 0x1FF);
            return word;
        };
        const sharedRead = ios[0].readUint32.bind(ios[0]);
        const sharedWrite = ios[0].writeUint32.bind(ios[0]);
        for (const [id, io] of ios.entries()) {
            const read = io.readUint32.bind(io);
            const write = io.writeUint32.bind(io);
            const incoming = queues[id], outgoing = queues[1 - id];
            io.readUint32 = (offset) => {
                if (offset === 0) return id;
                if (offset === 0x5c || (offset >= 0x100 && offset <= 0x17c)) return sharedRead(offset);
                if (offset === 0x50) return (incoming.length ? 1 : 0) | (outgoing.length < 8 ? 2 : 0);
                if (offset === 0x58) {
                    assert(incoming.length, 'SIO FIFO empty');
                    return incoming.shift();
                }
                return read(offset);
            };
            io.writeUint32 = (offset, value) => {
                if (offset === 0x50) return;
                if (offset >= 0x100 && offset <= 0x17c) return sharedWrite(offset, value);
                if (offset !== 0x54) return write(offset, value);
                if (!this.launched) {
                    /* Only the six-word boot ROM handshake is synthetic. The
                     * SDK trampoline and both CPU loops run from the image. */
                    launch.push(value);
                    incoming.push(value);
                    if (launch.length === 6) {
                        assert.deepEqual(launch.slice(0, 3), [0, 0, 1]);
                        cores[1].VTOR = launch[3];
                        cores[1].SP = launch[4];
                        cores[1].PC = launch[5] & ~1;
                        this.launched = true;
                    }
                    return;
                }
                assert(outgoing.length < 8, 'SIO FIFO full');
                outgoing.push(value);
                const other = cores[1 - id];
                other.eventRegistered = !other.waiting;
                other.waiting = false;
                if (id === 1) ++this.dispatches;
            };
        }
    }

    get mode() {
        const bank = this.word('la');
        if (!bank) return null; // MPU reset clears the pointer while it resets the engine.
        return bank === this.symbols.la_banks ? 11 : 12;
    }

    captured() {
        return this.received.splice(0);
    }

    stepCores() {
        const s = this.xipStream;
        if (s.ctr > 0 && this.cycle >= s.nextCycle) {
            const ch = this.mcu.dma.channels[4];
            if (ch && ch.active && ch.treq === 37) {
                while (s.ctr > 0 && ch.active && this.cycle >= s.nextCycle) {
                    ch.transfer();
                    s.nextCycle += s.wordCycles;
                }
            }
        }
        const [main, worker] = this.cores;
        const pc = main.PC;
        if (pc === this.symbols.la_render) {
            this.startCycle = this.cycle;
            this.endPC = main.LR & ~1;
        } else if (pc === this.endPC && this.startCycle) {
            this.runs.push(this.cycle - this.startCycle);
            this.startCycle = 0;
        }
        if (main.SP && main.SP < this.stackLow[0]) this.stackLow[0] = main.SP;
        const before = main.cycles;
        if (!main.waiting) main.executeInstruction();
        let elapsed = main.cycles - before;
        if (this.launched && !worker.waiting) {
            const { mcu } = this;
            mcu.core = worker;
            mcu.sio = this.ios[1];
            while ((!elapsed || this.lead < elapsed) && !worker.waiting) {
                const start = worker.cycles;
                worker.executeInstruction();
                this.lead += worker.cycles - start;
                if (worker.SP < this.stackLow[1]) this.stackLow[1] = worker.SP;
                if (!elapsed) break;
            }
            mcu.core = main;
            mcu.sio = this.ios[0];
            if (!elapsed) elapsed = this.lead;
            this.lead = Math.max(0, this.lead - elapsed);
        }
        if (!elapsed) throw Error('Both cores stalled at ' + [main, worker].map(c => c.PC.toString(16)));
        return elapsed;
    }

    get pending() {
        return (this.totalWords - this.mcu.readUint16(this.symbols.tail)) & 0xFFFF;
    }
}
