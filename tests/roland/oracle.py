"""Check local packed banks and scalar oscillators against PicoFaceCM's Munt."""

import argparse
import csv
import ctypes as ct
import os
import random
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path("build/la-dev")
ROMS = Path("build/roland-roms")
PACK = ROOT / "packed"
if os.name == "nt":
    _gcc_dir = os.add_dll_directory(str(Path(shutil.which("g++")).parent))


def library(name):
    return ct.CDLL(str((ROOT / (name + (".dll" if os.name == "nt" else ".so"))).resolve()))


def reference():
    ref = library("munt_ref")
    ref.ref_open.restype = ct.c_bool
    ref.ref_send.restype = ct.c_bool
    return ref


def start(ref, model):
    control = (ROMS / (model + "_CONTROL.ROM")).read_bytes()
    pcm = (ROMS / "CM32L_PCM.ROM").read_bytes()
    if model == "MT32":
        pcm = pcm[:524288]
    assert ref.ref_open(control, pcm, len(pcm)), model


def check_banks(ref):
    blob = (PACK / "roland.bin").read_bytes()
    for i, (model, size) in enumerate((("MT32", 524288), ("CM32L", 1048576))):
        start(ref, model)
        patches = ct.create_string_buffer(65536)
        pcm = ct.create_string_buffer(size)
        ref.ref_bank(patches, pcm)
        off = 1048576 + 51684 * i + 2532
        assert blob[off:off + 49152] == patches.raw[:32768] + patches.raw[49152:]
        assert all(x ^ y == 32767 for x, y in zip(memoryview(blob).cast("H"), memoryview(pcm.raw).cast("H")))
        ref.ref_close()
        print(model, "factory timbres and PCM matched")


def oscillators(repeats, frames=32):
    rng = random.Random(0x1A32)
    exp = (ct.c_uint16 * 4096).in_dll(library("roland"), "la_exp")
    for index in range(repeats):
        pitch = rng.randrange(59393)
        width, res, saw = rng.randrange(256), rng.randrange(1, 32), rng.randrange(2)
        amp = rng.randrange(1 << 19, 1 << 26)
        da = (rng.randrange(1 << 19, 1 << 26) - amp) // frames
        cutoff = rng.randrange(256 << 18)
        dc = (rng.randrange(256 << 18) - cutoff) // frames
        if index % 3 == 0:
            dc = 0
            cutoff = rng.choice((0, 127, 128, 129, 144, 192, 240)) << 18
        if index % 5 == 0:
            da = 0
        step = (exp[~pitch & 4095] << (pitch >> 12)) >> 9
        pcm, loop = (index & 3) < 2, index & 1
        tail = [2048 << 8, loop, 1, 0, 0, 0] if pcm else [
            4096, 1 << 19, max(0, width - 128) << 6, (32 - res) << 10,
            (31, 16, 12, 8, 5, 3, 2, 1)[res >> 2] << 2, saw]
        initial = struct.pack("<2I4i6I", 0, step if pcm else 2 * step, amp, da, cutoff, dc, *tail)
        yield initial, (pitch, width, res, saw, amp, da, cutoff, dc), pcm, loop


def check_oscillators(ref, repeats):
    k = library("roland")
    src = (PACK / "roland.bin").read_bytes()[4096:8192]
    raw = bytes(b ^ (0x7F if i & 1 else 0xFF) for i, b in enumerate(src))
    n = 64
    for initial, args, pcm, loop in oscillators(repeats, n):
        expected, actual = (ct.c_int16 * n)(), (ct.c_int16 * n)()
        ref.ref_wave(expected, n, *args, raw if pcm else None, loop)
        osc = ct.create_string_buffer(initial)
        if pcm:
            k.la_pcm_run(osc, actual, n, src)
        else:
            k.la_synth_run(osc, actual, n)
        if actual[:] != expected[:]:
            i = next(i for i in range(n) if actual[i] != expected[i])
            raise AssertionError((args, pcm, loop, i, actual[i], expected[i]))
    print(repeats * n, "LA32 oscillator samples matched")


def build(collection):
    sources = Path("rp2040/roland")
    mt = collection / "instruments/PicoFaceCM/mt32emu"
    subprocess.run([sys.executable, sources / "pack.py", ROMS, PACK], check=True)
    subprocess.run([sys.executable, collection / "tools/cm_extract/cm_make_tables.py", PACK / "TablesData.inc"],
                   check=True)
    flags = ["-shared", "-O3", "-fPIC"] if os.name != "nt" else ["-shared", "-O3", "-static-libgcc"]
    suffix = ".dll" if os.name == "nt" else ".so"
    parts = ("Analog", "BReverbModel", "Display", "File", "HotPath", "LA32FloatWaveGenerator", "Part",
             "PartialManager", "Poly", "ROMInfo", "Synth", "Tables", "sha1/sha1")
    subprocess.run(["g++", *flags, "-std=c++17", "-Wno-narrowing", "-fno-access-control",
                    "-DMT32EMU_MAX_SAMPLES_PER_RUN=32", "-I", mt, "-I", PACK, "tests/roland/munt.cpp",
                    *(mt / (part + ".cpp") for part in parts), "-o", ROOT / ("munt_ref" + suffix)], check=True)
    subprocess.run(["gcc", *flags, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", sources,
                    '-DLA_BANK_FILE="build/la-dev/packed/roland.bin"', PACK / "la_tables.c",
                    "tests/roland/kernel_reference.c", *(sources / name for name in
                    ("parts.c", "envelope.c", "midi.c", "render.c", "reverb.c", "worker.c", "bank.S")),
                    "-o", ROOT / ("roland" + suffix)], check=True)


def dt1(addr, *values, device=16):
    body = [addr >> 16, addr >> 8 & 127, addr & 127, *values]
    return bytes([0xF0, 0x41, device, 0x16, 0x12, *body, -sum(body) & 127, 0xF7])


def mixed(seed):
    rng = random.Random(seed)
    keys = []
    for ch in range(1, 9):
        yield [0xC0 + ch, rng.randrange(128)], 32
    for _ in range(140):
        ch, op = rng.randrange(1, 10), rng.random()
        if op < .43:
            key = rng.randrange(24, 109)
            keys.append((ch, key))
            msg = [0x90 + ch, key, rng.randrange(10, 128)]
        elif op < .68 and keys:
            ch, key = keys.pop(rng.randrange(len(keys)))
            msg = [0x80 + ch, key, 0]
        elif op < .78:
            msg = [0xB0 + ch, rng.choice((64, 1, 7, 10, 11, 123, 121, 120)), rng.randrange(128)]
        elif op < .89:
            msg = [0xC0 + ch, rng.randrange(128)]
        else:
            msg = [0xE0 + ch, rng.randrange(128), rng.randrange(128)]
        yield msg, rng.choice((256, 352, 512, 1024, 1280))


def cases(factory):
    # These sequences exercise simultaneous releases, reserve limits and slot reuse.
    for seed in (121, 142, 159, 164, 238, 268):
        yield "mixed", seed, mixed(seed)
    for prog in range(128):
        patch = ([0xC1, prog], 32)
        yield "dry", prog, [(dt1(0x100002, 0, 0), 0), patch, ([0x91, 60, 100], 8192), ([0x81, 60, 64], 8192)]
        yield "control", prog, [
            patch, ([0xB1, 10, 122], 32), ([0x91, 55, 116], 4783),
            *(([0xB1, c, v], 482) for c, v in ((1, 127), (11, 117), (7, 57), (10, 35), (101, 0), (100, 0), (6, 3))),
            ([0xE1, 52, 110], 5023), ([0xB1, 64, 127], 16), ([0x81, 55, 30], 500),
            ([0xB1, 64, 0], 3040), ([0xB1, 121, 0], 1024)]
        yield "retrigger", prog, [patch, *(([0x91, 60, 87 + k], 1071) for k in range(4)), ([0x81, 60, 0], 1280)]
        yield "steal", prog, [patch, *(([0x91, 37 + k, 85 + k], 320) for k in range(34)), ([0xB1, 123, 0], 6144)]
        yield "live", prog, [
            patch, ([0x91, 61, 104], 1719), (dt1(0x100000, 83), 1280), (dt1(0x030008, 20), 1280),
            (dt1(0x040036, 5), 512), ([0xC1, (prog + 1) % 128], 8192)]
        yield "channels", prog, [
            (dt1(0x10000D, 0, 0, 16), 48), ([0xC0, prog], 32),
            ([0x90, 65, 110], 6330), ([0xE0, 6, 33], 813), ([0x80, 65, 0], 4200)]
        yield "channel DT1", prog, [
            (dt1(0x10000D, 0, 1, 2, 3, 4, 5, 6, 7, 9), 16),
            (dt1(0, prog // 64, prog % 64, 24, 50, 5, 0, 1, device=0), 46), ([0x90, 51, 100], 5257),
            (dt1(0x02000E, 65, 32, 3, 1, 1, device=0), 1568), (dt1(0x100016, 32), 2160),
            (dt1(0x10000D, 8), 5120), ([0x98, 61, 104], 600)]
        extreme = [patch]
        for key, vel in ((0, 1), (38, 28), (94, 118), (127, 127)):
            extreme += [([0x91, key, vel], 3941), ([0x81, key, 0], 3456)]
        yield "key range", prog, extreme
        start_at = (prog * 3 % 128) * 256
        user = bytearray(factory[start_at:start_at + 246])
        user[10:13] = bytes([prog % 13, prog // 13, 15])
        yield "bank M", prog, [
            (dt1(0x080000, *user), 44), (dt1(0x050000, 2, 0), 32), ([0xC1, 0], 32),
            ([0x91, 53, 87], 6000), ([0x81, 53, 0], 8192), ([0x91, 60, 116], 1200)]
    for key in range(24, 109):
        yield "rhythm", key, [
            (dt1(0x100002, 0, 0), 0), ([0x99, key, 100], 8192), ([0x89, key, 64], 8192)]
    for mode in range(4):
        for time in range(8):
            for level in range(8):
                yield "reverb", (mode, time, level), [
                    (dt1(0x100001, mode, time, level), 0), ([0xC1, 0], 0),
                    ([0x91, 60, 100], 24576), ([0x81, 60, 64], 24576)]


def check_engine(ref):
    port = library("roland")
    port.la_ready.restype = ct.c_bool
    bank = (PACK / "roland.bin").read_bytes()
    a, b = (ct.c_int16 * 49152)(), (ct.c_int16 * 49152)()
    for index, model in enumerate(("MT32", "CM32L")):
        count = total = 0
        vectors = bytearray()
        for name, case, events in cases(memoryview(bank)[1048576 + 51684 * index + 2532:]):
            start(ref, model)
            port.la_reset(index)
            for event, frames in events:
                data = bytes(event)
                # A steal can take more than one block. The wire FIFO holds the next event.
                while not port.la_ready():
                    ref.ref_render(a, 32)
                    port.la_render(b, 32)
                    assert ct.string_at(a, 128) == ct.string_at(b, 128), (model, name, case, "steal")
                    total += 32
                assert ref.ref_send(data, len(data), bool(frames))
                for byte in data:
                    port.la_midi(byte)
                if not frames:
                    continue
                ref.ref_render(a, frames)
                port.la_render(b, frames)
                if name in ("dry", "rhythm") and data[0] >> 4 == 9:
                    vectors.extend(ct.string_at(a, 256 * 4))
                if ct.string_at(a, frames * 4) != ct.string_at(b, frames * 4):
                    pos = next(i for i in range(frames * 2) if a[i] != b[i])
                    raise AssertionError((model, name, case, data[:16], pos // 2, a[pos], b[pos]))
                total += frames
            count += 1
        print(model, count, "cases,", total, "stereo frames matched", flush=True)
        (ROOT / (model + "-attacks.raw")).write_bytes(vectors)

        # Short, isolated test note for I2S and PWM capture.
        start(ref, model)
        assert ref.ref_send(bytes([0xC1, 0]), 2, False)
        assert ref.ref_send(bytes([0x91, 60, 100]), 3, False)
        ref.ref_render(a, 2048)
        (ROOT / (model + ".raw")).write_bytes(ct.string_at(a, 2048 * 4))
        ref.ref_close()


def checksum(samples, value=0):
    for sample in samples:
        value = (31 * value + (sample & 65535)) & 0xFFFFFFFF
    return value


def check_board_record(ref):
    """Reproduce the checksums from both physical RP2040 benchmarks."""
    def send(*data):
        assert ref.ref_send(bytes(data), len(data), False)

    def chord(notes, frames, value=0):
        for i in range(notes):
            send(0x91, i + 46, 112)
        samples = (ct.c_int16 * (2 * frames))()
        ref.ref_render(samples, frames)
        return checksum(samples, value)

    with Path("tests/roland/rp2040-200mhz.csv").open(newline="") as f:
        for row in csv.DictReader(f):
            start(ref, row["model"])
            program = int(row["program"])
            send(0xC1, 0 if program == 255 else program)
            if program == 255:
                send(*dt1(0x04000A, 5, 0, 1))
                send(*dt1(0x040012, 0, 77))
            notes = 32 if program in (39, 81, 255) else 10 if program == 3 else 16
            assert chord(notes, 32 * int(row["blocks"])) == int(row["checksum"], 16), row
    bank = (PACK / "roland.bin").read_bytes()
    with Path("tests/roland/rp2040-xip-200mhz.csv").open(newline="") as f:
        for row in csv.DictReader(f):
            model = row["model"]
            attacks = (ROOT / (model + "-attacks.raw")).read_bytes()
            assert len(attacks) == 213 * 256 * 4
            assert checksum(memoryview(attacks).cast("H")) == int(row["attacks"], 16), row
            factory = 1048576 + 51684 * (model == "CM32L") + 2532
            value = 0
            for program in range(128):
                start(ref, model)
                send(0xC1, program)
                mask = bank[factory + program * 256 + 12]
                value = chord(32 // bin(mask).count("1"), 32 * 32, value)
            assert value == int(row["checksum"], 16), row
    ref.ref_close()
    print("Physical RP2040 SRAM and XIP checksums matched")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path, help="PicoVintageSynthCollection source directory")
    build(parser.parse_args().collection)
    reference_engine = reference()
    check_banks(reference_engine)
    check_oscillators(reference_engine, 16384)
    check_engine(reference_engine)
    check_board_record(reference_engine)
