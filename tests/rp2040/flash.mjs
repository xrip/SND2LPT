/* Approximate sample reads on the RP2040. rp2040js reads flash without wait states. */
export const missCycles = divider => 20 * divider + 10;

// Two ways per set, two independently valid words per line. Use LRU as an estimate.
export function watchSamples(mcu, onMiss) {
    const tags = new Uint32Array(2048);
    const valid = new Uint8Array(2048);
    const victim = new Uint8Array(1024);
    function read(offset) {
        const line = offset >>> 3;
        const set = line & 1023;
        const bit = 1 << ((offset >>> 2) & 1);
        let slot = set * 2;
        if (tags[slot + 1] === line) {
            ++slot;
        } else if (tags[slot] !== line) {
            slot += victim[set];
            tags[slot] = line;
            valid[slot] = 0;
        }
        victim[set] = 1 - (slot & 1);
        if (!(valid[slot] & bit)) {
            valid[slot] |= bit;
            onMiss();
        }
    }

    // The first 64 KiB hold the application. The bank follows it.
    const view = mcu.flashView;
    for (const name of ['getUint16', 'getUint32']) {
        const get = view[name].bind(view);
        view[name] = (offset, littleEndian) => {
            if (offset >= 65536) read(offset);
            return get(offset, littleEndian);
        };
    }
}
