"""Run the DOS COM against the release Thumb code with a simulated parallel cable."""

import subprocess
from pathlib import Path
from shutil import which

import unicorn as uc
from unicorn import arm_const as arm
from unicorn import x86_const as x86

image = Path("build/release/SND2LPT.bin").read_bytes()
com = Path("dos/SND2LPT.COM").read_bytes()
symbols = {
    r[2]: int(r[0], 16)
    for line in subprocess.check_output(
        [
            which("arm-none-eabi-nm") or "arm-none-eabi-nm.exe",
            "build/release/SND2LPT.elf",
        ],
        text=True,
    ).splitlines()
    if len(r := line.split()) == 3
}


def put(cpu, addr, n, size=4):
    cpu.mem_write(addr, n.to_bytes(size, "little"))


class Board:
    def __init__(self):
        u = self.cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
        for addr, size in [
            (0x08000000, 65536),
            (0x20000000, 8192),
            (0x40000000, 0x30000),
            (0x50000000, 0x2000),
            (0xE000E000, 4096),
        ]:
            u.mem_map(addr, size)
        u.mem_write(0x08000000, image)
        u.mem_write(0x20000000, image[symbols["_sidata"] - 0x08000000 :])
        put(u, symbols["g_sysclk_mhz"], 48, 1)
        self.tick = self.status = self.timer = 0
        u.hook_add(uc.UC_HOOK_MEM_WRITE, self.output, begin=0x50000018, end=0x50000018)
        u.hook_add(uc.UC_HOOK_MEM_READ, self.clock, begin=0x40002024, end=0x40002024)
        self.pc = symbols["vox_device_poll"]
        self.stop = 0x0800FFF0
        u.reg_write(arm.UC_ARM_REG_SP, 0x20002000)
        u.reg_write(arm.UC_ARM_REG_LR, self.stop | 1)

    def clock(self, u, access, addr, size, value, data):
        self.timer += 200
        put(u, addr, self.timer)

    def output(self, u, access, addr, size, value, data):
        for pin, mask in [(13, 0x40), (14, 0xA0)]:
            if value & (1 << pin):
                self.status |= mask
            if value & (1 << (16 + pin)):
                self.status &= ~mask

    def step(self, levels, ms=0, button=0):
        u = self.cpu
        put(u, 0x50000010, (levels & 255) | ((levels & 1024) << 2))
        put(u, 0x50001410, ((levels >> 8) & 3) | (button << 4))
        put(u, 0x50000410, (levels >> 4) & 128)
        self.tick = (self.tick - ms * 48000) & 0xFFFFFF
        put(u, 0xE000E018, self.tick)
        if self.pc == self.stop:
            self.pc = symbols["vox_device_poll"]
            u.reg_write(arm.UC_ARM_REG_LR, self.stop | 1)
        u.emu_start(self.pc | 1, self.stop, count=350)
        self.pc = u.reg_read(arm.UC_ARM_REG_PC)


def run(
    args, board=None, cable=lambda pins: pins, returns=0xE0, crossed=False
):
    cpu = uc.Uc(uc.UC_ARCH_X86, uc.UC_MODE_16)
    cpu.mem_map(0, 1 << 20)
    for reg in [
        x86.UC_X86_REG_CS,
        x86.UC_X86_REG_DS,
        x86.UC_X86_REG_ES,
        x86.UC_X86_REG_SS,
    ]:
        cpu.reg_write(reg, 0x1000)
    cpu.reg_write(x86.UC_X86_REG_SP, 0xFFFE)
    cpu.mem_write(0x10100, com)
    cpu.mem_write(0x10080, bytes([len(args)]) + args.encode() + b"\r")
    put(cpu, 0x408, 0x378, 2)
    put(cpu, 0x40A, 0x278, 2)
    base = 0x278 if "LPT2" in args or "ADDR278" in args else 0x378
    output = []
    levels = ticks = 0
    probes = []

    def interrupt(u, num, user):
        ax = u.reg_read(x86.UC_X86_REG_AX)
        if num == 0x16:
            probes.append(levels)
            u.reg_write(x86.UC_X86_REG_AX, 32)
        elif num == 0x21 and ax == 0x352D:
            u.reg_write(x86.UC_X86_REG_ES, 0)
            u.reg_write(x86.UC_X86_REG_BX, 0)
        elif num == 0x21 and ax >> 8 == 9:
            output.append(
                bytes(u.mem_read(0x10000 + u.reg_read(x86.UC_X86_REG_DX), 512))
                .split(b"$")[0]
                .decode()
            )
        elif num == 0x21 and ax >> 8 == 2:
            output.append(chr(u.reg_read(x86.UC_X86_REG_DL)))
        elif num == 0x21 and ax >> 8 == 0x4C:
            u.emu_stop()
        else:
            raise AssertionError((num, ax))

    def bios(u, access, addr, size, value, data):
        nonlocal ticks
        ticks += 1
        put(u, addr, ticks, 2)
        if board:
            for _ in range(27):
                board.step(cable(levels), 1)

    def write(u, port, size, value, user):
        nonlocal levels
        if port == base:
            levels = (levels & 0xF00) | value
        else:
            assert port == base + 2
            levels = (levels & 255) | ((value ^ 11) << 8)

        if board:
            board.step(cable(levels))

    def read(u, port, size, user):
        assert port == base + 1
        status = board.status if board else 0
        if crossed:
            status = (0x40 if status & 0x80 else 0) | (0xA0 if status & 0x40 else 0)

        return (status & returns) ^ 128

    cpu.hook_add(uc.UC_HOOK_INTR, interrupt)
    cpu.hook_add(uc.UC_HOOK_MEM_READ, bios, begin=0x46C, end=0x46C)
    cpu.hook_add(uc.UC_HOOK_INSN, write, None, 1, 0, x86.UC_X86_INS_OUT)
    cpu.hook_add(uc.UC_HOOK_INSN, read, None, 1, 0, x86.UC_X86_INS_IN)
    cpu.emu_start(0x10100, 0, count=500000)
    assert cpu.reg_read(x86.UC_X86_REG_AH) == 0x4C
    return cpu.reg_read(x86.UC_X86_REG_AL), "".join(output), probes


def manual():
    board = Board()
    for _ in range(55):
        board.step(0, 21, button=1)
    board.step(0, 21)
    assert board.pc != board.stop
    return board


def check():
    rc, text, _ = run("LPT2 LIST", Board())
    assert rc == 0 and "0x0278" in text and text.count("[available]") == 10, text
    assert text.count("[requires another chip]") == 3, text
    def swap_d2_d3(levels):
        return levels ^ 12 if (levels & 12) in (4, 8) else levels

    rc, text, _ = run("MT32 NOTSR", Board(), swap_d2_d3)
    assert rc == 1 and "No valid SND2LPT reply" in text and "Sent mode" not in text, text
    rc, text, _ = run("MT32 NOTSR", Board())
    assert rc == 1 and "requires another chip" in text and "Sent mode" not in text, text
    rc, text, _ = run("MIDI NOTSR", Board())
    assert rc == 0 and "Sent mode request" in text, text
    for device in (None, Board()):
        rc, text, _ = run("COVOX", device, returns=0)
        assert rc == 1 and "No valid SND2LPT reply" in text and "Sent mode" not in text, text
    device = Board()
    ok, text, _ = run("DIAG", device)
    assert device.cpu.mem_read(symbols["g_active_dev"], 1)[0] == 4
    assert ok == 0 and "PASS:" in text and text.count(" OK") == 15, text
    print(text)
    disconnected = False

    def drop_on_all_high(levels):
        nonlocal disconnected
        disconnected |= levels == 0xFFF
        return 0 if disconnected else levels

    code, text, _ = run("DIAG", Board(), drop_on_all_high)
    assert code == 1 and "Lost echo" in text and "FAIL ->" not in text, text
    code, text, _ = run("DIAG", Board(), crossed=True)
    assert code == 1 and text.count("wrong source") == 3 and text.count(" OK") == 12, (
        text
    )
    for mask in (0x40, 0x20, 0x80, 0x60, 0xA0, 0xC0):
        code, text, _ = run("LPT2 DIAG", Board(), returns=mask)
        assert (
            code == 1
            and text.count("FAIL (") == 3 - mask.bit_count()
            and "No echo" not in text
        ), text
    code, text, _ = run("DIAG ADDR278")
    assert code == 1 and "No valid response" in text and "Sent mode" not in text, text
    assert run("PINS")[2] == [1 << i for i in range(12)]
    assert "No valid SND2LPT reply" in run("OPL2 NOTSR")[1]
    for bit in range(12):
        mask = 1 << bit
        for high in (0, mask):
            code, text, _ = run(
                "DIAG", manual(), lambda v, mask=mask, high=high: (v & ~mask) | high
            )
            assert code == 1 and text.count("FAIL -> none / none") == 1, text
    code, text, _ = run("DIAG", manual(), lambda v: v & 0xF00)
    assert code == 1 and text.count("FAIL ->") == 8, text
    pins = ["02", "03", "04", "05", "06", "07", "08", "09", "01", "14", "16", "17"]
    for a in range(12):
        for b in range(a):

            def swap(v, a=a, b=b):
                return v ^ ((1 << a) | (1 << b)) if ((v >> a) ^ (v >> b)) & 1 else v

            code, text, _ = run("DIAG", manual(), swap)
            assert (
                code == 1 and text.count(" OK") == 13 and text.count("FAIL ->") == 2
            ), text
            for src, dst in [(a, b), (b, a)]:
                line = next(
                    line
                    for line in text.splitlines()
                    if line.startswith(pins[src] + " ")
                )
                assert line.endswith(f"FAIL -> {pins[dst]} / {pins[dst]}"), line
            if (a, b) == (3, 2):
                print(text)
    print(
        "Feature list, echo, no board, manual pin drive, partial returns, 24 stuck inputs and 66 swaps passed."
    )


if __name__ == "__main__":
    check()
