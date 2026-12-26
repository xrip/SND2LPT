# Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
"""Validates binary headers, exports, imports, and segments for the Windows driver kit."""
import os
import struct
import sys

def fail(msg):
    print("FAIL:", msg)
    sys.exit(1)

def read_file(path):
    if not os.path.isfile(path):
        fail(f"missing {path}")
    with open(path, "rb") as f:
        return f.read()

def parse_mz_header_offset(data, name):
    if data[:2] != b"MZ":
        fail(f"{name}: missing MZ magic")
    off = struct.unpack_from("<I", data, 0x3C)[0]
    if off + 4 > len(data):
        fail(f"{name}: invalid e_lfanew 0x{off:X}")
    return off

def check_vxd(path, label, expect_mflags, expect_sdk):
    data = read_file(path)
    le = parse_mz_header_offset(data, label)
    if data[le:le+2] != b"LE":
        fail(f"{label}: expected LE header, got {data[le:le+2]!r}")
    mod_flags = struct.unpack_from("<I", data, le + 0x10)[0]
    os_type   = struct.unpack_from("<H", data, le + 0x0A)[0]
    if os_type != 4:
        fail(f"{label}: expected OS type 4 (Win386 VxD), got {os_type}")
    if mod_flags != expect_mflags:
        fail(f"{label}: expected mflags 0x{expect_mflags:08X}, got 0x{mod_flags:08X}")
    obj_tbl_off = le + struct.unpack_from("<I", data, le + 0x40)[0]
    obj_count   = struct.unpack_from("<I", data, le + 0x44)[0]
    res_name_off = le + struct.unpack_from("<I", data, le + 0x58)[0]
    entry_tbl_off = le + struct.unpack_from("<I", data, le + 0x5C)[0]
    datapages_off = struct.unpack_from("<I", data, le + 0x80)[0]
    nres_name_off = struct.unpack_from("<I", data, le + 0x88)[0]
    nres_name_len = struct.unpack_from("<I", data, le + 0x8C)[0]
    page_size = struct.unpack_from("<I", data, le + 0x28)[0]

    def read_le_names(off, limit=None):
        out = []
        pos = off
        end = (off + limit) if limit else len(data)
        while pos < end and data[pos] != 0:
            nlen = data[pos]; pos += 1
            name = data[pos:pos+nlen].decode("ascii", "replace"); pos += nlen
            ordinal = struct.unpack_from("<H", data, pos)[0]; pos += 2
            out.append((name, ordinal))
        return out

    names = read_le_names(res_name_off) + (read_le_names(nres_name_off, nres_name_len) if nres_name_off else [])
    ddb_exports = [n for n in names if n[1] == 1]
    if not ddb_exports:
        fail(f"{label}: no ordinal-1 DDB export in LE name tables: {names}")

    # Check all LE objects have raddr == 0 and LCODE flags 0x2045.
    for i in range(obj_count):
        oe = obj_tbl_off + i * 24
        raddr = struct.unpack_from("<I", data, oe + 4)[0]
        oflags = struct.unpack_from("<I", data, oe + 8)[0]
        if raddr != 0:
            fail(f"{label}: obj {i+1} has non-zero raddr 0x{raddr:X}")
        if oflags != 0x2045:
            fail(f"{label}: obj {i+1} expected LCODE flags 0x2045, got 0x{oflags:04X}")

    # Parse entry table for bundle 1 (ordinal 1 -> object 1 + offset, flags 0x03).
    p = entry_tbl_off
    cnt = data[p]; p += 1
    etype = data[p]; p += 1
    if cnt < 1 or etype != 3:
        fail(f"{label}: unexpected entry bundle count={cnt} type={etype}")
    obj_num = struct.unpack_from("<H", data, p)[0]; p += 2
    eflags = data[p]; p += 1
    ddb_off = struct.unpack_from("<I", data, p)[0]
    if obj_num != 1:
        fail(f"{label}: DDB export must be in obj 1 (LCODE), got obj {obj_num}")
    if eflags != 0x03:
        fail(f"{label}: DDB entry flags expected 0x03, got 0x{eflags:02X}")

    # Map object number to file offset in data pages.
    if obj_num < 1 or obj_num > obj_count:
        fail(f"{label}: invalid DDB object number {obj_num}")
    obj_ent = obj_tbl_off + (obj_num - 1) * 24
    page_map_idx = struct.unpack_from("<I", data, obj_ent + 12)[0]
    # Object virtual address base check + data page offset (first page of obj).
    file_off = datapages_off + (page_map_idx - 1) * page_size + ddb_off
    if file_off + 0x50 > len(data):
        fail(f"{label}: DDB outside file bounds (0x{file_off:X})")
    ddb = data[file_off:file_off+0x50]
    sdk_ver = struct.unpack_from("<H", ddb, 0x04)[0]
    dev_id  = struct.unpack_from("<H", ddb, 0x06)[0]
    ddb_name = ddb[0x0C:0x14]
    if sdk_ver != expect_sdk:
        fail(f"{label}: expected SDK 0x{expect_sdk:04X}, got 0x{sdk_ver:04X}")
    if dev_id != 0x3E70:
        fail(f"{label}: expected DevID 0x3E70, got 0x{dev_id:04X}")
    if ddb_name != b"SND2LPT ":
        fail(f"{label}: expected DDB name b'SND2LPT ', got {ddb_name!r}")
    prev, ddb_sz, r1, r2, r3 = struct.unpack_from("<5I", ddb, 0x3C)
    expect_tail = (0x50726576, 0x50, 0x52737631, 0x52737632, 0x52737633)
    if (prev, ddb_sz, r1, r2, r3) != expect_tail:
        fail(f"{label}: bad DDB tail {(hex(prev), hex(ddb_sz), hex(r1), hex(r2), hex(r3))}")
    # Check LE fixups cover DDB_Control_Proc (+0x18), DDB_V86_API_Proc (+0x1C), DDB_PM_API_Proc (+0x20).
    fpt_off = le + struct.unpack_from("<I", data, le + 0x68)[0]
    frt_off = le + struct.unpack_from("<I", data, le + 0x6C)[0]
    p_s, p_e = struct.unpack_from("<II", data, fpt_off + (page_map_idx - 1) * 4)
    fix_bytes = data[frt_off + p_s : frt_off + p_e]
    patched_offs = set()
    fp = 0
    while fp + 6 <= len(fix_bytes):
        src_type = fix_bytes[fp]
        flags = fix_bytes[fp + 1]
        if (src_type & 0x0F) == 0x07 and flags == 0x00:
            src_off = struct.unpack_from("<H", fix_bytes, fp + 2)[0]
            patched_offs.add(src_off)
            fp += 7
        else:
            break
    for need in (0x18, 0x1C, 0x20):
        if (ddb_off + need) not in patched_offs:
            fail(f"{label}: missing LE fixup for DDB+0x{need:02X} (found {sorted(hex(x) for x in patched_offs)})")
    print(f"PASS {label}: LE flags=0x{mod_flags:08X} objs={obj_count} SDK=0x{sdk_ver:04X} DevID=0x{dev_id:04X} DDB={ddb_exports[0]} fixups={len(patched_offs)}")

def parse_ne(data, name):
    ne = parse_mz_header_offset(data, name)
    if data[ne:ne+2] != b"NE":
        fail(f"{name}: expected NE header, got {data[ne:ne+2]!r}")
    flags = struct.unpack_from("<H", data, ne + 0x0C)[0]
    seg_cnt = struct.unpack_from("<H", data, ne + 0x1C)[0]
    seg_off = ne + struct.unpack_from("<H", data, ne + 0x22)[0]
    res_off = ne + struct.unpack_from("<H", data, ne + 0x26)[0]
    nr_off  = struct.unpack_from("<I", data, ne + 0x2C)[0]
    nr_len  = struct.unpack_from("<H", data, ne + 0x20)[0]

    def read_names(off, limit=None):
        out = {}
        p = off
        end = (off + limit) if limit else len(data)
        while p < end and data[p] != 0:
            n = data[p]; p += 1
            s = data[p:p+n].decode("ascii", "replace").upper()
            p += n
            ordv = struct.unpack_from("<H", data, p)[0]; p += 2
            out[s] = ordv
        return out

    res_names = read_names(res_off)
    nr_names  = read_names(nr_off, nr_len) if nr_off and nr_len else {}
    all_names = {**res_names, **nr_names}
    segs = []
    for i in range(seg_cnt):
        sf = struct.unpack_from("<H", data, seg_off + i * 8 + 4)[0]
        segs.append(sf)
    return flags, segs, all_names

def check_drv(path):
    data = read_file(path)
    flags, segs, names = parse_ne(data, "SND2LPT.DRV")
    if not (flags & 0x8000):
        fail(f"SND2LPT.DRV: not marked as DLL (flags=0x{flags:04X})")
    for exp in ("WEP", "DRIVERPROC", "MODMESSAGE", "WODMESSAGE"):
        if exp not in names:
            fail(f"SND2LPT.DRV: missing export {exp} (have {sorted(names.keys())})")
    for i, sf in enumerate(segs):
        if sf & 0x0010: # MOVEABLE bit must be clear (FIXED)
            fail(f"SND2LPT.DRV: segment {i+1} is MOVEABLE (flags=0x{sf:04X}), must be FIXED")
    print(f"PASS SND2LPT.DRV: NE DLL flags=0x{flags:04X} fixed_segs={len(segs)} exports={sorted(k for k in names if k in ('WEP','DRIVERPROC','MODMESSAGE','WODMESSAGE','WAVETIMERPROC'))}")

def check_win16(path):
    data = read_file(path)
    flags, segs, names = parse_ne(data, "SND2WIN.EXE")
    if flags & 0x8000:
        fail(f"SND2WIN.EXE: unexpectedly marked as DLL")
    print(f"PASS SND2WIN.EXE: NE EXE flags=0x{flags:04X} segs={len(segs)}")

def check_win32(path):
    data = read_file(path)
    pe = parse_mz_header_offset(data, "SND2TRAY.EXE")
    if data[pe:pe+4] != b"PE\x00\x00":
        fail(f"SND2TRAY.EXE: expected PE header")
    opt = pe + 24
    subsys = struct.unpack_from("<H", data, opt + 68)[0]
    os_maj, os_min = struct.unpack_from("<HH", data, opt + 40)
    if subsys != 2:
        fail(f"SND2TRAY.EXE: expected GUI subsystem (2), got {subsys}")
    # Check required API names appear in import strings.
    for api in (b"Shell_NotifyIconA", b"DeviceIoControl", b"midiOutGetDevCapsA", b"waveOutGetDevCapsA"):
        if api not in data:
            fail(f"SND2TRAY.EXE: missing import {api.decode()}")
    print(f"PASS SND2TRAY.EXE: PE GUI subsys={subsys} OS={os_maj}.{os_min}")

def main():
    d = sys.argv[1] if len(sys.argv) > 1 else "build/win"
    check_vxd(os.path.join(d, "SND2LPT.VXD"), "SND2LPT.VXD", 0x00038000, 0x0400)
    check_vxd(os.path.join(d, "SND2LPT.386"), "SND2LPT.386", 0x00028000, 0x030A)
    check_drv(os.path.join(d, "SND2LPT.DRV"))
    check_win16(os.path.join(d, "SND2WIN.EXE"))
    check_win32(os.path.join(d, "SND2TRAY.EXE"))
    for inf in ("OEMSETUP.INF", "SND2LPT.INF"):
        read_file(os.path.join(d, inf))
        print(f"PASS {inf}: present")
    print("ALL BINARY CHECKS PASSED")

if __name__ == "__main__":
    main()
