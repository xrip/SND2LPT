"""Run from the repository root on Linux or WSL with Unicorn and Arm GCC."""

import random
import shutil
import struct
import subprocess
import sys
from pathlib import Path

from unicorn import UC_ARCH_ARM, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn import arm_const as arm

OUT = Path("build/la-dev")
SRC = Path("rp2040/roland")
TEST = Path("tests/roland")
BASE = 0x20000000
STOP = BASE + 0x3FFF0
STATE, INPUT, DEST = BASE + 0x20000, BASE + 0x21000, BASE + 0x23000


def tool(name):
    name = "arm-none-eabi-" + name
    return shutil.which(name) or name + ".exe"


def build():
    flags = [tool("gcc"), "-mcpu=cortex-m0plus", "-mthumb", "-std=c11", "-O3",
             "-Wall", "-Wextra", "-Werror", "-ffreestanding", "-I" + str(SRC)]
    kernels = ("pcm_run", "synth_run", "ring", "mix", "allpass", "comb")
    rename = ["-Dla_" + f + "=ref_" + f for f in kernels]
    linker = OUT / "kernels.ld"
    linker.write_text("""
SECTIONS {
    .code 0x20000000 : { *(.time_critical.*) *(.text*) *(.rodata*) *(.data*) }
}
""")
    obj, elf = OUT / "ref.o", OUT / "kernels.elf"
    subprocess.run([*flags, *rename, "-c", TEST / "kernel_reference.c", "-o", obj], check=True)
    subprocess.run([*flags, "-nostdlib", "-T", linker, SRC / "la32_m0.S", obj,
                    OUT / "packed/la_tables.c", "-o", elf], check=True)
    subprocess.run([tool("objcopy"), "-O", "binary", elf, OUT / "kernels.bin"], check=True)
    symbols = {tokens[2]: int(tokens[0], 16) for line in
               subprocess.check_output([tool("nm"), elf], text=True).splitlines()
               if len(tokens := line.split()) == 3}
    return symbols


class Arm:
    def __init__(self, symbols, code):
        self.symbols = symbols
        self.cpu = cpu = Uc(UC_ARCH_ARM, UC_MODE_MCLASS | UC_MODE_THUMB)
        cpu.ctl_set_cpu_model(arm.UC_CPU_ARM_CORTEX_M0)
        cpu.mem_map(BASE, 0x42000)
        cpu.mem_write(BASE, code)

    def call(self, name, *args):
        cpu = self.cpu
        for i, value in enumerate(args):
            cpu.reg_write(arm.UC_ARM_REG_R0 + i, value)
        for i in range(4, 12):
            cpu.reg_write(arm.UC_ARM_REG_R0 + i, 0xABCD0000 + i)
        cpu.reg_write(arm.UC_ARM_REG_SP, BASE + 0x42000)
        cpu.reg_write(arm.UC_ARM_REG_LR, STOP | 1)
        cpu.emu_start(self.symbols[name] | 1, STOP, count=1000000)
        assert cpu.reg_read(arm.UC_ARM_REG_PC) == STOP, name
        assert cpu.reg_read(arm.UC_ARM_REG_SP) == BASE + 0x42000
        for i in range(4, 12):
            assert cpu.reg_read(arm.UC_ARM_REG_R0 + i) == 0xABCD0000 + i, (name, i)
        return cpu.reg_read(arm.UC_ARM_REG_R0)

    def compare(self, name, state, data, args):
        def run(prefix):
            self.cpu.mem_write(STATE, state)
            self.cpu.mem_write(DEST - 4, b"\xaa" * 4 + data + b"\xbb" * 4)
            result = self.call(prefix + name, *args)
            return (result if name in ("pcm_run", "comb") else None,
                    self.cpu.mem_read(STATE, len(state)), self.cpu.mem_read(DEST - 4, len(data) + 8))

        ref = run("ref_")
        actual = run("la_")
        if ref != actual:
            for label, a, b in zip(("length", "state", "output"), ref, actual):
                if a != b:
                    raise AssertionError((name, label, state.hex(), args, a, b))


def check(repeats):
    symbols = build()
    target = Arm(symbols, (OUT / "kernels.bin").read_bytes())
    rng = random.Random(32000)
    count = 0
    for i in range(repeats):
        n = 1 + i % 32
        count += n
        level = rng.randrange(1 << 19, 67117057)
        da = (rng.randrange(1 << 19, 67117057) - level) // n
        cutoff = rng.randrange(300 << 18)
        dc = (rng.randrange(300 << 18) - cutoff) // n
        if i % 5 == 0:
            dc = 0
            cutoff = rng.choice([0, 127, 128, 129, 144, 239, 240]) << 18
        res = rng.randrange(1, 32)
        factor = rng.randrange(4096, 524289)
        if i % 8 in (1, 2):
            factor = 4096
            cutoff = rng.choice((0, 80 << 18, (128 << 18) - 1, 128 << 18, 129 << 18))
            dc = (rng.randrange((129 << 18) + 1) - cutoff) // n if i & 8 else 0
        half = rng.randrange(1 << 19, (factor << 8) - (1 << 19) + 1)
        synth = struct.pack("<2I4i6I", rng.randrange(1 << 20), rng.randrange(1, 370728),
                            level, da, cutoff, dc, factor, half, rng.randrange(128) << 6,
                            (32 - res) << 10, (31,16,12,8,5,3,2,1)[res >> 2] << 2, i & 1)
        target.compare("synth_run", synth, bytes(2*n), (STATE, DEST, n))

        target.cpu.mem_write(INPUT, rng.randbytes(4096))
        pos = rng.randrange(2048 * 256) if i % 3 else 2047 * 256 + rng.randrange(256)
        pcm = struct.pack("<2I4i6I", pos, rng.randrange(1, 185365), level, da,
                          0, 0, 2048 * 256, (i >> 2) & 1, (i >> 1) & 1, 0, 0, 0)
        target.compare("pcm_run", pcm, bytes(2*n), (STATE, DEST, n, INPUT))
        target.compare("ring", b"", rng.randbytes(2*n), (DEST, INPUT, n, i & 1))
        pan = rng.choice([0, 8192, -8192, rng.randrange(-8192, 8193)])
        pan = (pan & 65535) | ((rng.randrange(-8192, 8193) & 65535) << 16)
        target.compare("mix", b"", rng.randbytes(4*n), (DEST, INPUT, pan, n))
        target.compare("allpass", rng.randbytes(2*n), rng.randbytes(2*n), (DEST, STATE, n))
        line = STATE + 32
        left = line + (2*n if i & 1 else 0)
        right = line + (4*n if i & 2 else -2)
        comb = struct.pack("<3Ii3I", line, left, right, rng.randrange(-32768, 32768),
                           rng.randrange(256), rng.randrange(256), i % 3)
        mix = struct.pack(f"<{2*n}i", *(rng.randrange(-98304, 98304) for _ in range(2*n)))
        target.compare("comb", comb + rng.randbytes(4 + 6*n), mix, (STATE, INPUT, DEST, n))
    print(count, "frames per kernel matched Arm GCC -O3, including registers and state")


if __name__ == "__main__":
    check(int(sys.argv[1]) if len(sys.argv) > 1 else 2048)
