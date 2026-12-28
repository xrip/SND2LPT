"""Run SND2LPT.COM against a simulated VOXF loader. No serial or LPT access."""

import struct
import sys
from functools import reduce
from operator import xor
from pathlib import Path

import unicorn as uc
from unicorn import x86_const as x


def run(name, data, chip, shift, go=0x5A, *, legacy=False, bank_status=0x5A):
    u = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_16)
    u.mem_map(0, 1 << 20)
    for reg in (x.UC_X86_REG_CS, x.UC_X86_REG_DS, x.UC_X86_REG_ES, x.UC_X86_REG_SS):
        u.reg_write(reg, 0x1000)
    u.reg_write(x.UC_X86_REG_SP, 0xFFFE)
    u.mem_write(0x10100, Path("dos/SND2LPT.COM").read_bytes())
    args = b" FLASH " + name.encode()
    u.mem_write(0x10080, bytes([len(args)]) + args + b"\r")
    u.mem_write(0x408, struct.pack("<H", 0x378))
    cursor = tick = last = ack = late = next_page = bank_end = starts = 0
    sent = bytearray()
    stream = bytearray()
    result = []
    bits = []

    def intr(cpu, no, user):
        nonlocal cursor
        ax = u.reg_read(x.UC_X86_REG_AX)
        dx = u.reg_read(x.UC_X86_REG_DX)
        assert no == 0x21, (no, ax)
        if ax == 0x352D:
            u.reg_write(x.UC_X86_REG_ES, 0)
            u.reg_write(x.UC_X86_REG_BX, 0)
        elif ax == 0x3D00:
            assert bytes(u.mem_read(0x10000 + dx, 64)).split(b"\0")[0].decode() == name
            u.reg_write(x.UC_X86_REG_AX, 6)
        elif ax in (0x4200, 0x4202):
            cursor = 0 if ax == 0x4200 else len(data)
            u.reg_write(x.UC_X86_REG_AX, cursor & 65535)
            u.reg_write(x.UC_X86_REG_DX, cursor >> 16)
        elif ax >> 8 == 0x3F:
            block = data[cursor : cursor + u.reg_read(x.UC_X86_REG_CX)]
            if block:
                u.mem_write(0x10000 + dx, block)
            cursor += len(block)
            u.reg_write(x.UC_X86_REG_AX, len(block))
        elif ax >> 8 == 0x02:
            result.append(chr(dx & 255))
        elif ax >> 8 == 0x09:
            result.append(bytes(u.mem_read(0x10000 + dx, 256)).split(b"$")[0].decode())
        elif ax >> 8 == 0x4C:
            u.emu_stop()
        elif ax >> 8 != 0x3E:
            raise AssertionError(hex(ax))
        u.reg_write(x.UC_X86_REG_EFLAGS, u.reg_read(x.UC_X86_REG_EFLAGS) & ~1)

    def reply(values):
        for val in values:
            bits.extend([(val >> i) & 1 for i in range(8)])

    def write(cpu, port, size, value, user):
        nonlocal last, ack, late, next_page, bank_end, starts
        if port == 0x378:
            last = value
            return
        assert port == 0x37A
        if value == 14:
            assert last == 0xED
            return
        if bits:
            if value == 15:
                ack = bits.pop(0)
            else:
                ack = 0
            return
        if not sent and value == 11 and not stream:
            return
        if value == 11 and ack == 0:
            return
        ack = (value >> 2) & 1
        sent.append(last)
        if sent == b"VOXF":
            k = 16 if chip == 0x33 else 64
            if chip == 0x40 and (not legacy or starts):
                k |= 0x80
            starts += 1
            next_page = bank_end = 0
            reply([chip, shift, k, chip ^ shift ^ k ^ 0xA5])
            sent.clear()
        elif sent == b"GO":
            assert next_page and (not bank_end or next_page == bank_end)
            # RP2040 writes the complete image before this ACK. One read takes one tick here.
            late = 100 if chip == 0x40 else 0
            reply([go])
            sent.clear()
        elif sent[0] == ord("B") and len(sent) == 4:
            assert chip == 0x40 and (starts > 1 or not legacy)
            assert 0 < next_page <= 512 and not bank_end
            assert sent[3] == sent[1] ^ sent[2] ^ 0xA5
            next_page = 512
            bank_end = 512 + sent[1] + 256 * sent[2]
            sent.clear()
            reply([bank_status])
        elif sent[0] == ord("P") and len(sent) == (1 << shift) + 6:
            block = sent[4:-2]
            assert sent[1] + 256 * sent[2] == next_page
            next_page += 1
            check = sent[1:3] + block
            assert reduce(xor, check) == sent[-2] and sum(check) % 256 == sent[-1]
            stream.extend(block)
            sent.clear()
            reply([0x5A])

    def read(cpu, port, size, user):
        nonlocal late
        assert port == 0x379
        if late:
            late -= 1
            return (ack ^ 1) << 6
        return ack << 6

    def clock(cpu, access, addr, size, val, user):
        nonlocal tick
        tick += 1
        u.mem_write(addr, struct.pack("<H", tick & 65535))

    u.hook_add(uc.UC_HOOK_INTR, intr)
    u.hook_add(uc.UC_HOOK_MEM_READ, clock, begin=0x46C, end=0x46C)
    u.hook_add(uc.UC_HOOK_INSN, write, None, 1, 0, x.UC_X86_INS_OUT)
    u.hook_add(uc.UC_HOOK_INSN, read, None, 1, 0, x.UC_X86_INS_IN)
    u.emu_start(0x10100, 0, count=20000000 + 140 * len(data))
    rc = u.reg_read(x.UC_X86_REG_AX)
    print(name, len(stream), hex(rc), ''.join(result).strip().splitlines()[-1])
    return rc, stream


def uf2(app, bank):
    count = (len(app) + len(bank)) // 256
    output = bytearray()
    for start, payload in ((0x10000000, app), (0x10010000, bank)):
        for pos in range(0, len(payload), 256):
            output.extend(struct.pack("<8I256s220xI", 0x0A324655, 0x9E5D5157, 0x2000,
                                      start + pos, 256, len(output) // 512, count, 0xE48BFF56,
                                      payload[pos:pos + 256], 0x0AB16F30))
    return output


def check():
    pico = b"\x00\xb5" + bytes(range(256)) * 3
    images = {
        name: (Path("docs/firmware") / name).read_bytes()
        for name in ["CH32PSG.BIN", "CH32OPL2.BIN", "CH32MIDI.BIN", "SND2LPT.BIN"]
    }
    images["RP2040.BIN"] = pico
    targets = {"SND2LPT.BIN": (0x32, 7), "RP2040.BIN": (0x40, 7)}
    for name, data in images.items():
        chip, shift = targets.get(name, (0x33, 6))
        rc, received = run(name, data, chip, shift)
        assert rc == 0x4C00
        size = 1 << shift
        assert received == data.ljust((len(data) + size - 1) // size * size, b"\xff")
    arm = images["SND2LPT.BIN"][:128]
    boot = Path("docs/firmware/CH32BOOT.BIN").read_bytes()
    assert run("INVALID.BIN", arm, 0x32, 8) == (0x4C01, b"")
    assert run("INVALID.BIN", arm, 0x33, 6) == (0x4C01, b"")
    assert run("CH32BOOT.BIN", boot, 0x33, 6) == (0x4C01, b"")
    assert run("TEST.BIN", arm, 0x32, 7, 0)[0] == 0x4C01
    assert run("SND2LPT.BIN", arm, 0x40, 7) == (0x4C01, b"")
    assert run("RP2040.BIN", pico, 0x32, 7) == (0x4C01, b"")
    assert run("RP2040.BIN", pico, 0x40, 7, 0xE2)[0] == 0x4C01
    bank = b"GMWB" + (bytes(range(256)) * 260)[4:]
    app = pico.ljust(1016, b"\0") + struct.pack("<4sI", b"VOX2", len(bank))
    full = bytes(uf2(app, bank))
    assert run("FULL.UF2", full, 0x40, 7) == (0x4C00, app + bank)
    assert run("FULL.UF2", full, 0x40, 7, legacy=True) == (0x4C00, app + app + bank)
    assert run("FULL.UF2", full, 0x40, 7, bank_status=0xE4) == (0x4C01, app)
    assert run("FULL.UF2", full, 0x32, 7) == (0x4C01, b"")
    assert run("FULL.UF2", full, 0x33, 6) == (0x4C01, b"")
    for offset in (4, 8, 12, 16, 20, 24, 28, 508, 4 * 512 + 12, 4 * 512 + 32, 3 * 512 + 32 + 248):
        broken = bytearray(full)
        broken[offset] ^= 1
        assert run("BAD.UF2", bytes(broken), 0x40, 7) == (0x4C01, b"")
    assert run("SHORT.UF2", full[:-512], 0x40, 7) == (0x4C01, b"")


def check_full(path):
    """Check a local UF2 against a board with the previous application-only loader."""
    image = path.read_bytes()
    app = bytearray()
    bank = bytearray()
    for pos in range(0, len(image), 512):
        address = struct.unpack_from("<I", image, pos + 12)[0]
        payload = app if address < 0x10010000 else bank
        payload.extend(image[pos + 32:pos + 288])
    assert app and bank
    rc, received = run(path.name.upper(), image, 0x40, 7, legacy=True)
    assert rc == 0x4C00 and received == app + app + bank


if __name__ == "__main__":
    check()
    for filename in sys.argv[1:]:
        check_full(Path(filename))
