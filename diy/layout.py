"""SND2LPT perfboard. Run from the project root. Coordinates always use the top view."""

import csv
import sys
from itertools import pairwise
from math import ceil, dist
from pathlib import Path

from sexpdata import loads

ch32 = "--ch32" in sys.argv
board = "SND2LPT"
chip = "CH32V003F4P6" if ch32 else "PY32F003F18P6TU"
unused = {11, 12, 13, 15} if ch32 else {13, 15}
out = Path("diy/ch32" if ch32 else "diy")
out.mkdir(exist_ok=True)
pitch = 2.54
W, H = 40, 60


def pt(h):
    return ((float(h[1:]) - 7.5) * pitch + 20, (ord(h[0]) - 74.5) * pitch + 30)


def cup(i):
    return (W / 2 + ((6.5 - i) if i <= 13 else (19 - i)) * 2.7686, -1.5)


parts = {}


def place(ref, holes, pins=None):
    a = holes.split()
    parts[ref] = dict(zip(map(str, pins or range(1, len(a) + 1)), a, strict=True))


place(
    "J1",
    " ".join(["A" + str(14 - i) for i in range(1, 13)] + ["B" + str(26 - i) for i in range(14, 26)]),
    [*range(1, 13), *range(14, 26)],
)
header = [f"F{i}" for i in range(12, 2, -1)] + [f"L{i}" for i in range(3, 13)]
place("U1", " ".join(header[10:] + header[:10] if ch32 else header))
place("C1", "M11 M9" if ch32 else "E4 E6")
place("C2", "N6 N5" if ch32 else "N10 N11")
place("R1", "N7 Q7")
place("R2", "N4 Q4")
place("C3", "Q8 Q9")
place("C4", "Q3 Q2")
place("C5", "S9 T9")
place("C6", "S2 T2")
if not ch32:
    place("R3", "D4 D1")
    place("R4", "C4 C1")
place("J2", "I1 J1", [1, 4])
place("J3", "T4 T5 T6", "RST")
place("J4", "D1 E1 F1 G1" if ch32 else "F14 G14 H14 I14")
place("SW1", "R11 R13")
nets = {}
# The perfboard has a button, a four-pin header and no USB bulk capacitor.
nets["R11"] = "GND" if ch32 else "+5V"
nets["R13"] = "BTN_MODE"
header_pins = {"3": "1", "4": "2", **({"5": "3"} if ch32 else {"1": "3", "2": "4"})}
if ch32:
    nets["G1"] = "NRST"
for f in loads(Path(f"pcb/{board}.kicad_pcb").read_text())[1:]:
    if type(f) != list or str(f[0]) != "footprint":
        continue
    ref = next(a[2] for a in f if type(a) == list and str(a[0]) == "property" and a[1] == "Reference")
    if ref in ("U1", "U2"):
        if ref != ("U2" if ch32 else "U1"):
            continue
        ref = "U1"
    if ref == "C7" or (ch32 and ref in ("R3", "R4")):
        continue
    for a in f:
        if type(a) != list or str(a[0]) != "pad":
            continue
        for n in a:
            if type(n) != list or str(n[0]) != "net" or n[1].startswith("unconnected-"):
                continue
            pin = a[1]
            if ref == "J1" and int(pin) in unused:
                continue
            if ref == "J4":
                if pin not in header_pins:
                    continue
                pin = header_pins[pin]
            name = n[1][1:]
            if name == "BOOT":
                name = "BTN_MODE"
            if ch32:
                name = name.removesuffix("_TX").removesuffix("_RX")
            hole = parts[ref][pin]
            net = nets.setdefault(hole, name)
            assert net == name
holes = [h for p in parts.values() for h in p.values()]
assert len(set(holes)) == len(holes) and set(holes) - nets.keys() == {
    parts["J1"][str(i)] for i in unused if i != 13
}
assert all(0 < pt(h)[0] < W and 0 < pt(h)[1] < H for h in holes)
# A chain ends at each solder joint. Commas mark bends in insulated wire.
py_routes = [
    (
        "Returns and supply",
        "B1 B2 B3 B4 B5 B6 B7 B8|B6 E6 F6|F6 J1|F6,K9 N11|F6,M5.5 R5|R5,R2 Q2|R5,R9 Q9|R5 T5|I1 F4 E4|E4,D5.5,D13.5 F14|B8,C13 G14|F4,H4,H9,K11.5,O12 R11",
    ),
    (
        "Data and ISP",
        "A12,C13.5,K13.5 L11|A11,C12.5,K12.5 L12|A10 F12 H14|A9 F11 I14|A8 F10|A7 F9|A6 F8|A5 F7",
    ),
    (
        "Control and status",
        "A13,J13 L8|B12,I11 L9|B10,D5 F5|B9,I6 L6|A4 F3|A3 D1|A2 C1|C4 D4 L3|L7,M7,M13 R13|L10 N10",
    ),
]
ch_routes = [
    (
        "Returns and supply",
        "B1 B2 B3 B4 B5 B6 B7 B8|B8 L9 M9|B1 E1 J1|M9,N8.5,R8.5 R5|R5,R2 Q2|R5,R9 Q9 R11|R5 T5|M9 N5|I1,H2,H10 L11 M11|I1,H1.5,E1.5 D1",
    ),
    ("Data and SWIO", "A12,D13,K13 L12|A11 F12|A10 F11|A9 F10|A8 F9|A7 F8|A6 F7|A5 F6|F1 F5|G1,I3 L6 N6"),
    (
        "Control and status",
        "A13,E13.5,K13.5 L10|B12,D4 F4|B10,C3 F3|B9,H2.5 L3|A4,E2,H2 L7|L8,K8,K13 R13",
    ),
]
groups = (ch_routes if ch32 else py_routes) + [
    ("Stereo output", "L5 N7|L4 N4|Q7 Q8 S9|Q4 Q3 S2|T2 T4|T9 T6")
]


def edge(i):
    return (pt("A" + str(14 - i))[0], 2.0)


wires = []
nets["R5"] = "GND"
nodes = {h: {h} for h in nets}
for g, (_, routes) in enumerate(groups):
    for route in routes.split("|"):
        ends = route.split()
        for a, b in pairwise(ends):
            h, *bends = a.split(",")
            k = b.split(",")[0]
            assert nets[h] == nets[k], (h, k)
            path = list(map(pt, [h, *bends, k]))
            wires.append((g, nets[h], h, k, path))
            union = nodes[h] | nodes[k]
            for q in union:
                nodes[q] = union
for h, net in nets.items():
    assert nodes[h] == {k for k, n in nets.items() if n == net}, h


def length(path):
    return 5 * ceil((sum(map(dist, path, path[1:])) + 12) / 5)


if __name__ == "__main__":
    with (out / "cuts.csv").open("w", newline="") as fp:
        w = csv.writer(fp)
        w.writerow(["Group", "Net", "From", "To", "Rough cut mm"])
        for i in range(1, 26):
            if i in unused:
                continue
            h = parts["J1"][str(i)]
            if i <= 12:
                w.writerow(["Top", nets[h], "cup " + str(i), "edge above " + h, 15])
                w.writerow(["Top", nets[h], "edge above " + h, h, 15])
            else:
                w.writerow(["Bottom", nets[h], "cup " + str(i), h, 25])
        w.writerow(["Ground bus", "GND", "B1", "B8 via every pad", 30])
        for g, n, a, b, p in wires[7:]:
            w.writerow([groups[g][0], n, a, b, length(p)])
    print(len(nets), len(set(nets.values())), len(wires))
