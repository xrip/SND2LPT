"""Generate a simplified YD-RP2040 module on 2.54 mm pin headers. The origin is pin 1."""

from pathlib import Path

import cadquery as cq

BOARD_Z = 2.54  # Height of the header plastic
TOP_Z = BOARD_Z + 1.6
CENTER_X = 8.89

model = cq.Assembly(name="YD-RP2040")
black = cq.Color(0.05, 0.05, 0.05)
dark = cq.Color(0.15, 0.15, 0.16)
metal = cq.Color(0.76, 0.79, 0.82)
gold = cq.Color(0.83, 0.69, 0.22)
white = cq.Color(0.93, 0.93, 0.9)


def box(name, x, y, z, width, length, height, color):
    """Center at x and y in footprint coordinates (Y down), bottom at z."""
    solid = cq.Workplane("XY", origin=(x, -y, z)).box(width, length, height, centered=(True, True, False))
    model.add(solid, name=name, color=color)


box("Board", CENTER_X, 24.13, BOARD_Z, 22.86, 53.34, 1.6, black)
box("USB", CENTER_X, 1.51, TOP_Z, 8.94, 8.1, 3.2, metal)
box("RP2040", CENTER_X, 29.2, TOP_Z, 7, 7, 0.9, dark)
box("Flash", 10.8, 18.6, TOP_Z, 6, 5, 0.8, dark)
box("RGB", CENTER_X, 43.8, TOP_Z, 5, 5, 1.6, white)
for name, x, y in (("Boot", 3.8, 18.3), ("User", 3.4, 43.8), ("Reset", 14.3, 43.8)):
    box(name, x, y, TOP_Z, 3, 4, 1.6, metal)

for side, x in (("Left", 0), ("Right", 2 * CENTER_X)):
    box(side + "Header", x, 24.13, 0, 2.5, 50.8, BOARD_Z, black)
    pins = (
        cq.Workplane("XY", origin=(x, -24.13, -3))
        .rarray(1, 2.54, 1, 20)
        .rect(0.64, 0.64)
        .extrude(TOP_Z + 1 + 3)
    )
    model.add(pins, name=side + "Pins", color=gold)

model.export(str(Path(__file__).resolve().parent / "SND2LPT.3dshapes" / "YD-RP2040.step"))
