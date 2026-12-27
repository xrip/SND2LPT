# SPDX-License-Identifier: GPL-3.0-or-later
"""Make the RP2040 UF2 files from the release binaries and local Roland ROMs."""
import struct
from pathlib import Path

from pack import load_bank


def make_uf2(app, bank):
    if not 0 < len(app) <= 65536:
        raise ValueError("Application must fit in the first 64 KiB of flash")
    # Match picotool's sector padding before the gap and the bank tag in bank.S.
    app += bytes(-len(app) % 4096)
    bank += b"LA32"
    count = (len(app) + len(bank) + 255) // 256
    image = bytearray()
    for base, data in ((0x10000000, app), (0x10010000, bank)):
        for offset in range(0, len(data), 256):
            image.extend(struct.pack(
                "<8I256s220xI", 0x0A324655, 0x9E5D5157, 0x2000, base + offset,
                256, len(image) // 512, count, 0xE48BFF56, data[offset:offset + 256], 0x0AB16F30
            ))
    return image


def main():
    root = Path(__file__).resolve().parent
    bank = load_bank(root)
    for clock in ("200MHZ", "400MHZ"):
        for name in ("RP32LA", "RP32LAPW"):
            path = root / clock / (name + ".BIN")
            output = path.with_suffix(".uf2")
            output.write_bytes(make_uf2(path.read_bytes(), bank))
            print(output)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(str(error))
