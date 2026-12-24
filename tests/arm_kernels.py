"""Run from the project root on Linux or WSL with Unicorn and Arm GNU tools."""

from pathlib import Path
from shutil import which
from subprocess import run

from unicorn import (
    UC_ARCH_ARM,
    UC_MODE_MCLASS,
    UC_MODE_THUMB,
    UC_PROT_EXEC,
    UC_PROT_READ,
    Uc,
)
from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_SP,
    UC_CPU_ARM_CORTEX_M0,
)

out = Path("build/kernel-test")
out.mkdir(exist_ok=True, parents=True)
suffix = "" if which("arm-none-eabi-gcc") else ".exe"
gcc = [
    "arm-none-eabi-gcc" + suffix,
    "-mcpu=cortex-m0plus",
    "-mthumb",
    "-O2",
    "-std=c11",
    "-ffreestanding",
    "-ffunction-sections",
    "-fdata-sections",
    "-Ipy32",
]
objcopy = "arm-none-eabi-objcopy" + suffix
linker = out / "test.ld"
linker.write_text("""
SECTIONS {
    .text 0x08000000 (READONLY) : {
        KEEP(*(.text.entry))
        *(.text*) *(.ramfunc*) *(.rodata*) *(.data*)
    }
    .bss 0x20000000 (NOLOAD) : { *(.bss*) }
}
""")

kernels = {
    "ay": ("py32/ay_synth.c", "ay_synth_sample", 1),
    "cms": ("py32/square_synth.c", "cms_synth_sample", 1),
    "midi": ("py32/midi_synth.c", "midi_synth_render16", 16),
    "opl2": ("py32/opl2_fast.c", "opl2_fast_write", 16),
}
refs = []
for chip, (source, symbol, _) in kernels.items():
    obj = out / (chip + ".o")
    name = "ref_" + chip
    run(
        [
            *gcc,
            "-D" + chip.upper() + "_REFERENCE",
            f"-D{symbol}={name}",
            *(["-Dmidi_synth_write_byte=ref_midi_write"] if chip == "midi" else []),
            "-c",
            source,
            "-o",
            obj,
        ],
        check=True,
    )
    keep = ["-G", name]
    if chip == "midi":
        keep.extend(["-G", "ref_midi_write"])
    run([objcopy, *keep, obj], check=True)
    refs.append(obj)

for chip, (source, _, block) in kernels.items():
    image = out / (chip + ".bin")
    elf = image.with_suffix(".elf")
    run(
        [
            *gcc,
            "-nostdlib",
            "-Wl,--gc-sections",
            "-T",
            linker,
            f"-Dcheck_{chip}=entry",
            "tests/arm_kernels.c",
            source,
            "py32/opl2_kernels_m0.S" if chip == "opl2" else f"py32/{chip}_kernel_m0.S",
            *refs,
            "-lgcc",
            "-o",
            elf,
        ],
        check=True,
    )
    run([objcopy, "-O", "binary", elf, image], check=True)
    cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M0)
    cpu.mem_map(0x08000000, 65536)
    cpu.mem_map(0x20000000, 8192)
    cpu.mem_write(0x08000000, image.read_bytes())
    cpu.mem_protect(0x08000000, 65536, UC_PROT_READ | UC_PROT_EXEC)
    for seed in (42, 0, 0xFFFFFFFF, 0x13579BDF):
        cpu.reg_write(UC_ARM_REG_SP, 0x20002000)
        cpu.reg_write(UC_ARM_REG_LR, 0x0800FFF1)
        cpu.reg_write(UC_ARM_REG_R0, seed)
        cpu.reg_write(UC_ARM_REG_R1, 250000 // block)
        cpu.emu_start(0x08000001, 0x0800FFF0, timeout=60000000)
        if (
            cpu.reg_read(UC_ARM_REG_PC) != 0x0800FFF0
            or cpu.reg_read(UC_ARM_REG_SP) != 0x20002000
        ):
            raise RuntimeError(f"{chip} failed to return cleanly")
        mismatch = cpu.reg_read(UC_ARM_REG_R0)
        if mismatch:
            raise RuntimeError(f"{chip} mismatch at block {mismatch}, seed {seed}")
    print(f"{chip} matched 1,000,000 frames and states")
