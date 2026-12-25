"""Run SND2LPT.COM against a simulated VOXF loader. No serial or LPT access."""

import struct
from functools import reduce
from operator import xor
from pathlib import Path

import unicorn as uc
from unicorn import x86_const as x


def run(name, data, chip, shift, go=0x5A):
    u = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_16)
    u.mem_map(0, 1 << 20)
    for reg in (x.UC_X86_REG_CS, x.UC_X86_REG_DS, x.UC_X86_REG_ES, x.UC_X86_REG_SS):
        u.reg_write(reg, 0x1000)
    u.reg_write(x.UC_X86_REG_SP, 0xFFFE)
    u.mem_write(0x10100, Path("dos/SND2LPT.COM").read_bytes())
    args = b" FLASH " + name.encode()
    u.mem_write(0x10080, bytes([len(args)]) + args + b"\r")
    u.mem_write(0x408, struct.pack("<H", 0x378))
    cursor = tick = last = ack = late = 0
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
            u.reg_write(x.UC_X86_REG_AX, cursor)
            u.reg_write(x.UC_X86_REG_DX, 0)
        elif ax >> 8 == 0x3F:
            block = data[cursor : cursor + u.reg_read(x.UC_X86_REG_CX)]
            if block:
                u.mem_write(0x10000 + dx, block)
            cursor += len(block)
            u.reg_write(x.UC_X86_REG_AX, len(block))
        elif ax >> 8 == 0x09:
            result.append(bytes(u.mem_read(0x10000 + dx, 256)).split(b"$")[0].decode())
        elif ax >> 8 == 0x4C:
            u.emu_stop()
        elif ax >> 8 not in (2, 0x3E):
            raise AssertionError(hex(ax))
        u.reg_write(x.UC_X86_REG_EFLAGS, u.reg_read(x.UC_X86_REG_EFLAGS) & ~1)

    def reply(values):
        for val in values:
            bits.extend([(val >> i) & 1 for i in range(8)])

    def write(cpu, port, size, value, user):
        nonlocal last, ack, late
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
            reply([chip, shift, k, chip ^ shift ^ k ^ 0xA5])
            sent.clear()
        elif sent == b"GO":
            # RP2040 writes the complete image before this ACK. One read takes one tick here.
            late = 100 if chip == 0x40 else 0
            reply([go])
            sent.clear()
        elif sent[0] == ord("P") and len(sent) == (1 << shift) + 6:
            block = sent[4:-2]
            assert sent[1] + 256 * sent[2] == len(stream) // len(block)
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
    u.emu_start(0x10100, 0, count=20000000)
    rc = u.reg_read(x.UC_X86_REG_AX)
    print(name, len(stream), hex(rc), result[-1].strip())
    return rc, stream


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


if __name__ == "__main__":
    check()
