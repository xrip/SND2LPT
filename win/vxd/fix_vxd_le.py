# Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
"""Normalizes Open Watcom LE VxD header fields to match Windows 95/98 VxDs."""
import struct
import sys

def normalize(path, mflags):
    with open(path, "rb") as f:
        data = bytearray(f.read())
    le = struct.unpack_from("<I", data, 0x3C)[0]
    if data[le:le+2] != b"LE":
        raise SystemExit(f"{path}: missing LE header")

    # Set module flags (0x00038000 dynamic .VXD, 0x00028000 static .386).
    struct.pack_into("<I", data, le + 0x10, mflags)

    # Zero reloc base (raddr) on all objects and map DGROUP (0x2043) to LCODE (0x2045).
    obj_off = le + struct.unpack_from("<I", data, le + 0x40)[0]
    obj_cnt = struct.unpack_from("<I", data, le + 0x44)[0]
    for i in range(obj_cnt):
        base = obj_off + i * 24
        struct.pack_into("<I", data, base + 4, 0)
        oflags = struct.unpack_from("<I", data, base + 8)[0]
        if oflags == 0x00002043:
            struct.pack_into("<I", data, base + 8, 0x00002045)
        elif oflags != 0x00002045:
            raise SystemExit(f"{path}: unexpected object {i + 1} flags 0x{oflags:08X}")

    # Mark ordinal-1 DDB entry as exported + shared (0x03).
    ent_off = le + struct.unpack_from("<I", data, le + 0x5C)[0]
    cnt, etype = data[ent_off], data[ent_off + 1]
    if cnt < 1 or etype != 3:
        raise SystemExit(f"{path}: unexpected entry table ({cnt}, {etype})")
    data[ent_off + 4] = 0x03

    with open(path, "wb") as f:
        f.write(data)

if __name__ == "__main__":
    normalize(sys.argv[1], int(sys.argv[2], 16))
