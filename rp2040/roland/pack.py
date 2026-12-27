# SPDX-License-Identifier: GPL-3.0-or-later
"""Convert local MT-32 and CM-32L ROMs to the SND2LPT flash layout.

The ROM maps and LA32 math follow Munt and PicoFaceCM. See NOTICE.md.
"""
import argparse
import hashlib
import math
import struct
import sys
from array import array
from pathlib import Path


def read_rom(path, size, digest):
    data = path.read_bytes()
    if len(data) != size or hashlib.sha1(data).hexdigest() != digest:
        raise ValueError(f"{path} does not match the required ROM revision")
    return data


def timbre(rom, address, compressed, limits):
    common = rom[address:address + 14]
    address += 14
    result = bytearray(min(v, m) for v, m in zip(common, limits))
    for i in range(4):
        # A compressed entry always stores the first partial. Muted slots repeat the last one.
        if not compressed or i == 0 or common[12] & (1 << i):
            partial = rom[address:address + 58]
            address += 58
        result.extend(min(v, m) for v, m in zip(partial, limits[14:]))
    return result + b"?" * 10  # Munt initializes unused factory slot bytes to 0x3F.


def bank(rom, cm):
    if cm:
        wave_map, rhythm, reserve, pan, program = 0x8100, 0x8580, 0x4F93, 0x4FAE, 0x4F9C
        max_rhythm, max_patch, max_system, max_timbre = 0x48CB, 0x48CF, 0x48E8, 0x48FF
        groups = [(0x8000, 0x8000, 64), (0x8080, 0x8000, 64), (0x8500, 0, 64)]
    else:
        wave_map, rhythm, reserve, pan, program = 0x3000, 0x73FE, 0x57B1, 0x57CC, 0x57BA
        max_rhythm, max_patch, max_system, max_timbre = 0x523C, 0x5248, 0x5258, 0x51F4
        groups = [(0x8000, 0, 64), (0xC000, 0x4000, 64), (0x3200, 0, 30)]
    limits = rom[max_timbre:max_timbre + 72]
    result = bytearray()
    for offset, length in ((max_patch, 16), (max_rhythm, 4), (max_system, 23),
                           (max_timbre, 72), (program, 8), (pan, 9), (reserve, 9)):
        result.extend(rom[offset:offset + length])
    result.extend(bytes(3))
    result.extend(rom[rhythm:rhythm + 85 * 4])
    count = 256 if cm else 128
    for i in range(count):
        pos, flags, pitch = struct.unpack_from("<BBH", rom, wave_map + 4 * i)
        shift = 11 + ((flags >> 4) & 7)
        if pos * 2048 + (1 << shift) > count * 2048:
            raise ValueError(f"PCM wave {i} outside ROM")
        result.extend(struct.pack("<IHBB", pos * 2048, pitch, shift, flags))
    result.extend(bytes((256 - count) * 8))
    for group, (table, offset, size) in enumerate(groups):
        for index in range(size):
            addr = (struct.unpack_from("<H", rom, table + 2 * index)[0] + offset) & 65535
            result.extend(timbre(rom, addr, cm or group == 2, limits))
    if not cm:
        result.extend(result[-30 * 256:])
        result.extend(bytes(4 * 256))
    if len(result) != 51684:
        raise ValueError("Invalid parameter bank size")
    return result


def pcm_words(data):
    # Sign in bit 15. The remaining bits store attenuation in half log units.
    samples = array("H")
    for a, b in struct.iter_unpack("BB", data):
        word = (a & 127) << 7 | (b & 64) << 8 | (b & 63) << 1 | (b >> 7)
        samples.append(((a & 128) << 8) | (32767 - word))
    if sys.byteorder != "little":
        samples.byteswap()
    return samples.tobytes()


def f32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def tables():
    def log2f(x):
        return f32(f32(math.log(x)) / f32(0.6931472))

    level = [min(255, int(1 + f32(2 - f32(math.log10(i + 1))) * 128)) for i in range(101)]
    time = [64] + [math.ceil(f32(64 + log2f(i) * 8)) for i in range(1, 256)]
    volume = [255] + [int(106.31 - 16 * log2f(i)) for i in range(1, 101)]
    width = [int(f32(f32(i * 2.55) + 0.5)) for i in range(101)]
    sin = [8191] + [int(f32(0.5 - 1024 * log2f(f32(math.sin(f32((i + .5) / 1024 * f32(math.pi)))))))
                   for i in range(1, 512)]
    exp = [8191] + [8191 - int(f32(8191.5 - f32(2 ** (13 - i / 512)))) for i in range(1, 513)]
    exp12 = [b + ((a - b) * t >> 3) for a, b in zip(exp, exp[1:]) for t in reversed(range(8))]
    ramp = [0] + [((exp[512 - (i & 7) * 64] << (i >> 3)) + 64) >> 9 for i in range(1, 128)]
    return (("uint16_t", "la_exp", exp12), ("uint16_t", "la_sin", [4 * x for x in sin + sin[::-1]]),
            ("uint32_t", "la_ramp_step", ramp), ("uint8_t", "la_level", level),
            ("uint8_t", "la_time", time), ("uint8_t", "la_master", volume), ("uint8_t", "la_width", width))


def load_bank(roms):
    mt = read_rom(roms / "MT32_CONTROL.ROM", 65536, "b083518fffb7f66b03c23b7eb4f868e62dc5a987")
    cm = read_rom(roms / "CM32L_CONTROL.ROM", 65536, "a439fbb390da38cada95a7cbb1d6ca199cd66ef8")
    pcm = read_rom(roms / "CM32L_PCM.ROM", 1048576, "289cc298ad532b702461bfc738009d9ebe8025ea")
    # The first 512 KiB of CM-32L PCM are exactly the MT-32 PCM ROM.
    if hashlib.sha1(pcm[:524288]).hexdigest() != "f6b1eebc4b2d200ec6d3d21d51325d5b48c60252":
        raise ValueError("Invalid MT-32 PCM bank")
    return pcm_words(pcm) + bank(mt, False) + bank(cm, True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("roms", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    result = load_bank(args.roms)
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / "roland.bin").write_bytes(result)
    with (args.output / "la_tables.c").open("w", encoding="ascii", newline="\n") as out:
        out.write('#include "bank.h"\n')
        for ctype, name, values in tables():
            out.write(f"const {ctype} {name}[{len(values)}] = {{\n")
            for i in range(0, len(values), 16):
                out.write("    " + ", ".join(map(str, values[i:i + 16])) + ",\n")
            out.write("};\n")
    print(f"Roland bank: {len(result)} bytes, two models, one shared PCM pool")


if __name__ == "__main__":
    main()
