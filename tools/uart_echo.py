import argparse
import subprocess as sp
import sys
import time
from functools import reduce
from operator import xor
from pathlib import Path

import serial

root = Path(__file__).resolve().parents[1]
args = argparse.ArgumentParser()
args.add_argument("release", type=Path)
args.add_argument("port", nargs="?")
action = args.add_mutually_exclusive_group()
action.add_argument(
    "--boot", action="store_true", help="load into SRAM from a fresh ROM reset"
)
action.add_argument(
    "--synced", action="store_true", help="load from a synchronized ROM session"
)
action.add_argument("--reset", action="store_true", help="reset a running SRAM probe")
args.add_argument("--baud", type=int, default=38400)
opt = args.parse_args()
fw = opt.release
probe = root / "build/uart_echo"
probe.parent.mkdir(exist_ok=True)


def build():
    syms = {
        a[2]: int(a[0], 16)
        for line in sp.check_output(
            ["arm-none-eabi-nm", fw / "py32vox.elf"], text=True
        ).splitlines()
        if len(a := line.split()) == 3
    }
    if not (
        syms["_edata"] <= 0x20001400
        and syms["_sbss"] == 0x20001400
        and 0x20001400 <= syms["g_active_dev"] < 0x20001D00
    ):
        raise RuntimeError(
            "The release memory layout is incompatible with the SRAM probe"
        )
    defs = {
        "HAL": "vox_hal_init",
        "POLL": "vox_device_poll",
        "ECHO": "lpt_echo",
        "LEVELS": "lpt_levels",
        "MHZ": "g_sysclk_mhz",
    }
    flags = [f"-DRELEASE_{k}={syms[v]:#x}u" for k, v in defs.items()]
    sp.run(
        [
            "arm-none-eabi-gcc",
            "-mcpu=cortex-m0plus",
            "-mthumb",
            "-Os",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-ffreestanding",
            "-ffunction-sections",
            "-fdata-sections",
            "-DPY32VOX_BENCH=1",
            *flags,
            "-Ipy32",
            "-nostdlib",
            "-Wl,--gc-sections",
            "-Ttools/uart_echo.ld",
            "tools/uart_echo.c",
            "-o",
            probe.with_suffix(".elf"),
            "-lgcc",
        ],
        cwd=root,
        check=True,
    )
    sp.run(
        [
            "arm-none-eabi-objcopy",
            "-O",
            "binary",
            probe.with_suffix(".elf"),
            probe.with_suffix(".bin"),
        ],
        check=True,
    )
    return probe.with_suffix(".bin").read_bytes()


boot = opt.boot or opt.synced
if not opt.port or boot:
    data = build()
    print("SRAM bytes", len(data))
if not opt.port:
    sys.exit()


def ack():
    v = s.read(1)
    if v != bytes([121]):
        raise RuntimeError("ROM ACK: " + v.hex())


def cmd(c):
    s.write(bytes([c, c ^ 255]))
    ack()


def packet(d):
    s.write(d + bytes([reduce(xor, d)]))
    ack()


def address(a):
    packet(a.to_bytes(4, "big"))


def read(a, n):
    cmd(0x11)
    address(a)
    cmd(n - 1)
    d = s.read(n)
    if len(d) != n:
        raise RuntimeError(f"Short read at {a:#x}")
    return d


def upload():
    if opt.boot:
        s.write(bytes([127]))
        ack()
    cmd(2)
    if s.read(4) != bytes.fromhex("01044079"):
        raise RuntimeError("Unexpected chip ID")
    print("PID 0440")
    release_bin = probe.with_suffix(".release.bin")
    sp.run(
        ["arm-none-eabi-objcopy", "-O", "binary", fw / "py32vox.elf", release_bin],
        check=True,
    )
    expected = release_bin.read_bytes()
    if expected != (fw / "py32vox.bin").read_bytes():
        raise RuntimeError("ELF/BIN mismatch")
    for i in range(0, len(expected), 256):
        if read(0x8000000 + i, 256) != expected[i : i + 256].ljust(256, b"\xff"):
            raise RuntimeError(f"Flash mismatch at {i:#x}")
        time.sleep(0.003)
    print("Flash matches release")
    if len(data) > 3072:
        raise RuntimeError("Probe exceeds reserved SRAM")
    for i in range(0, len(data), 128):
        block = data[i : i + 128].ljust(128, b"\0")
        a = 0x20000800 + i
        cmd(0x31)
        address(a)
        packet(bytes([127]) + block)
        if read(a, 128) != block:
            raise RuntimeError(f"SRAM mismatch at {a:#x}")
    print("SRAM verified")
    cmd(0x21)
    address(0x20000800)
    time.sleep(0.25)
    s.baudrate = 115200
    s.parity = "N"


def check(ch):
    s.reset_input_buffer()
    s.write(ch)
    if not s.read_until(b"GO\r\n").endswith(b"GO\r\n"):
        raise RuntimeError("No start marker from the SRAM probe")
    if ch == b"L":
        s.break_condition = True
    try:
        msg = s.read_until(b"END\r\n", 4096)
    finally:
        s.break_condition = False
    if b"ECHO " not in msg:
        raise RuntimeError(repr(msg[-120:]))
    lines = msg.split(b"ECHO ")[-1].splitlines()
    entry, n, f, r, mhz = [int(v, 16) for v in lines[0].split()]
    print(f"{mhz} MHz, entry {entry:03X}, {n} frames, D0->D7 {f}/16 D7->D0 {r}/16")
    if n != 24 or len(lines) != 26:
        raise RuntimeError("Incomplete timer sequence")
    bridge = f == r == 16
    if bridge:
        print("BRIDGE: D0 and D7 follow each other in both directions")
    fallback = ch == b"E" and entry != 0x5EB
    if fallback:
        print("Entry pattern differs from 5EB. Direct echo call.")
    names = [f"D{i}" for i in range(8)] + ["STROBE", "AUTOFEED", "INIT", "SELIN"]
    uart_mask = (1 << 2) | (1 << 3)
    mismatch = 0
    good_ack = good_busy = 0
    for i, line in enumerate(lines[1:-1]):
        exp, actual, a, b = [int(v, 16) for v in line.split()]
        expected = ((1 << (i // 2)) ^ (4095 if i % 2 else 0)) & ~8
        if ch == b"E":
            expected |= 8
        if exp != expected:
            raise RuntimeError("Bad stimulus sequence")
        mismatch |= actual ^ expected
        good_ack += a == (actual | 0xA000)
        good_busy += b == (actual | 0x3000)
    print(f"Echo of measured levels: ACK {good_ack}/24, BUSY {good_busy}/24")
    for bit, name in enumerate(names):
        if mismatch & (1 << bit):
            print(
                name,
                "shares UART; level mismatch"
                if uart_mask & (1 << bit)
                else "input mismatch",
            )
    time.sleep(0.1)
    if bridge or good_ack != n or good_busy != n or mismatch & ~uart_mask:
        return "FAIL"
    if fallback or mismatch:
        return "PARTIAL"
    return "PASS"


with serial.Serial(
    opt.port, opt.baud if boot else 115200, parity="E" if boot else "N", timeout=2
) as s:
    if boot:
        upload()
    s.reset_input_buffer()
    s.write(b"?")
    banner = s.read_until(b"\n")
    if b"PY32 ECHO SRAM" not in banner:
        raise RuntimeError("No SRAM probe on this port")
    if opt.reset:
        s.write(b"R")
    else:
        results = [check(b"E"), check(b"L")]
        if "FAIL" in results:
            sys.exit("FAIL: check the reported inputs and return paths")
        if "PARTIAL" in results:
            sys.exit("PARTIAL: 48 echoes matched; UART pin coverage incomplete")
        print("PASS: 48 frames, both status pads")
