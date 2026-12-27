"""Run the DOS mode query and pin test against each CH32 application."""
import re
from pathlib import Path

import unicorn as uc
from unicorn import riscv_const as rv

from lpt_diag import put, run


class Board:
    def __init__(self, edition):
        path = Path("build", "ch32-" + edition, "CH32" + edition.upper())
        image = path.with_suffix(".bin").read_bytes()
        link = path.with_suffix(".map").read_text()
        symbols = {name: int(addr, 16) for addr, name in
                   re.findall(r" (0x[0-9a-f]+) +([a-z_0-9]+)(?: =|$)", link, re.M)}
        cpu = self.cpu = uc.Uc(uc.UC_ARCH_RISCV, uc.UC_MODE_RISCV32)
        for addr, size in [(0, 0x10000), (0x20000000, 0x1000), (0x40000000, 0x30000), (0xE0000000, 0x10000)]:
            cpu.mem_map(addr, size)
        cpu.mem_write(0, image)
        cpu.mem_write(0x20000000, image[symbols["_sidata"]:])
        cpu.reg_write(rv.UC_RISCV_REG_GP, 0x20000400)
        cpu.reg_write(rv.UC_RISCV_REG_SP, 0x20000800)
        self.poll = symbols["vox_device_poll"]
        self.pc = self.stop = 0xF000
        self.status = self.tick = 0
        cpu.hook_add(uc.UC_HOOK_MEM_WRITE, self.output, begin=0x40010810, end=0x40010810)
        cpu.hook_add(uc.UC_HOOK_MEM_READ, self.clock, begin=0xE000F008, end=0xE000F008)

    def output(self, cpu, access, addr, size, value, user):
        if value & 2:
            self.status = 0x40
        if value & (2 << 16):
            self.status = 0

    def clock(self, cpu, access, addr, size, value, user):
        self.tick += 100
        put(cpu, addr, self.tick & 0xFFFFFFFF)

    def step(self, levels, ms=0):
        cpu = self.cpu
        put(cpu, 0x40010808, 4)  # PA2 button released.
        put(cpu, 0x40011008, levels & 255)
        put(cpu, 0x40011408, ((levels >> 8) & 1) | ((levels >> 7) & 28))
        self.tick += ms * 48000
        if self.pc == self.stop:
            self.pc = self.poll
            cpu.reg_write(rv.UC_RISCV_REG_RA, self.stop)
        cpu.emu_start(self.pc, self.stop, count=450)
        self.pc = cpu.reg_read(rv.UC_RISCV_REG_PC)


for edition, mask in [("psg", 0x26F), ("opl2", 0x01F), ("midi", 0x08F)]:
    rc, text, _ = run("LIST", Board(edition))
    assert rc == 0 and len(text.splitlines()) == 14, text
    for i, row in enumerate(text.splitlines()[1:]):
        expected = "requires different firmware" if 0x2FF & (1 << i) else "requires another chip"
        if mask & (1 << i):
            expected = "available"
        assert expected in row, row
    rc, text, _ = run("DIAG", Board(edition))
    assert rc == 0 and "PASS: 12 inputs and ACK" in text, text
    print("PASS CH32", edition, "LIST and DIAG")
