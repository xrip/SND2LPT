from itertools import pairwise

import pymupdf
from layout import (
    board,
    ch32,
    chip,
    cup,
    edge,
    groups,
    holes,
    length,
    nets,
    out,
    parts,
    pt,
    unused,
    wires,
)
from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.pdfgen.canvas import Canvas

pdf = out / "workshop.pdf"
c = Canvas(str(pdf), pagesize=A4)
c.setTitle(f"{board.upper()}   /   40 x 60 mm perfboard")
ink = "#13283A"
teal = "#007967"
orange = "#C44D15"
pale = "#E6EFEE"
muted = "#506679"
blue = "#2158BD"
violet = "#7C42B0"
red = "#CD2E3B"
white = "#FFFFFF"


def label(x, y, s, size=10, color=ink, b=False, mid=False):
    c.setFillColor(HexColor(color))
    c.setFont("Helvetica-Bold" if b else "Helvetica", size)
    (c.drawCentredString if mid else c.drawString)(x * mm, (297 - y) * mm, str(s))


def box(x, y, w, h, color, r=0):
    c.setFillColor(HexColor(color))
    c.roundRect(x * mm, (297 - y - h) * mm, w * mm, h * mm, r * mm, fill=1, stroke=0)


def dot(x, y, r, color):
    c.setFillColor(HexColor(color))
    c.circle(x * mm, (297 - y) * mm, r * mm, fill=1, stroke=0)


def line(a, b, w, color):
    c.setStrokeColor(HexColor(color))
    c.setLineWidth(w * mm)
    c.setLineCap(1)
    c.line(a[0] * mm, (297 - a[1]) * mm, b[0] * mm, (297 - b[1]) * mm)


def page(title, sub):
    label(
        13,
        15,
        f"{board.upper()}    /    PERFBOARD                                         {chip}",
        9,
        teal,
        True,
    )
    label(13, 28, title, 24, ink, True)
    label(13, 36, sub, 10, muted)
    line((13, 42), (197, 42), 0.4, teal)
    line((13, 278), (197, 278), 0.25, muted)
    label(13, 285, "40 x 60 mm    /    14 x 20 holes    /    2.54 mm pitch", 9, muted)
    label(175, 285, f"{c.getPageNumber():02}    /    07", 9, teal, True)


def frame(x, y, s, flip=False, axis=True):
    global pos, scale
    scale = s

    def pos(a):
        u, v = pt(a) if isinstance(a, str) else a
        return x + s * (40 - u if flip else u), y + s * v

    box(x, y, 40 * s, 60 * s, pale, s * 0.6)
    for i in range(1, 15):
        X = pos("A" + str(i))[0]
        if axis:
            label(X, y + 60 * s + 4.2, i, 8, muted, True, True)
        for j in range(20):
            h = chr(j + 65) + str(i)
            X, Y = pos(h)
            if axis and i == 1:
                label(x - 3.2, Y + 0.95, h[0], 8, muted, True, True)
            dot(X, Y, 0.74 * s, "#B0C4C3")
            dot(X, Y, 0.46 * s, white)
    for i in range(1, 13):
        X, Y = pos(edge(i))
        for v in (Y, y + 58 * s):
            box(X - 0.91 * s, v - 1.32 * s, 1.82 * s, 2.64 * s, "#A7BBB9", 0.24 * s)


def tag(h, v, col=teal, rad=1.03):
    x, y = pos(h)
    dot(x, y, rad * scale, col)
    label(x, y + 0.3 * scale, v, scale * 2.35, white, True, True)


def entry(x, y, a, b):
    label(x, y, a, 9, ink, True)
    label(x, y + 4.5, b, 8.6, muted)


def route(a, b, color, w=0.46):
    line(pos(a), pos(b), scale * (w + 0.26), white)
    line(pos(a), pos(b), scale * w, color)


def assembly():
    for ref, pins in parts.items():
        if ref in ("U1", "J1"):
            continue
        a, b = next(iter(pins.values())), list(pins.values())[-1]
        x, y = pos(a)
        u, v = pos(b)
        color = blue if ref.startswith("R") else orange if ref.startswith("C") else ink
        line((x, y), (u, v), scale * 1.78, color)
        for h in pins.values():
            dot(*pos(h), 0.42 * scale, white)
        if ref[0] == "J":
            for h in pins.values():
                tag(
                    h,
                    {
                        "+5V": "+",
                        "GND": "G",
                        "SWIO": "S",
                        "NRST": "R",
                        "LPT_D2_TX": "T",
                        "LPT_D3_RX": "R",
                        "AUD_R_OUT": "R",
                        "AUD_L_OUT": "L",
                    }[nets[h]],
                    red if nets[h] == "+5V" else ink,
                )
        else:
            if ref in ("C5", "C6"):
                tag(a, "+", orange)
            X, Y = (x + u) / 2, (y + v) / 2
            if ref in ("C1", "R3", "R4", "C2", "SW1", "C3", "C4"):
                X += scale * ({"C1": 4.15, "R3": 3.95, "R4": 3.95, "SW1": 0}.get(ref, 3.34))
            else:
                X += scale * 1.97
            if ref in ("R3", "R4"):
                X = pos("A6")[0]
            if ref in ("C3", "C4"):
                X = pos("A1" if ref == "C4" else "A10")[0]
                Y += 0.34 * scale
            if ch32 and ref == "C2":
                X = pos("A3")[0]
            if ref == "SW1":
                Y -= scale * 1.75
            box(X - 2.96, Y - 1.74, 5.92, 3.48, pale, 0.55)
            label(X, Y + 0.83, ref, 8, ink, True, True)
    x, y = pos((7.3, 17.2))
    box(x, y, 25.4 * scale, 18 * scale, teal, 1.2)
    for i, h in parts["U1"].items():
        tag(h, i, orange if i == "1" else ink)
    X, Y = pos((20, 26.19))
    label(X, Y - 3, "U1    /    0.65 mm", 11, white, True, True)
    label(X, Y + 3, "Pin 1 at " + parts["U1"]["1"], 9, white, False, True)
    for i in range(1, 13):
        h = parts["J1"][str(i)]
        if i in unused:
            continue
        route(edge(i), h, teal)
        tag(h, i)
    for i in range(14, 26):
        tag(parts["J1"][str(i)], i, muted if i not in unused else "#B8C4C5")


page(
    "Component placement",
    "Top view. Keep the DB25 at the top. Coordinates stay the same when you turn the board over.",
)
frame(17, 53, 2.85)
assembly()
label(74, 49, "J1    /    DB25 MALE    /    PIN 1 ON RIGHT", 9, teal, True, True)
for i, (a, b) in enumerate(
    [
        ("U1    /    SSOP20 adapter", "L3 to L12, F12 to F3" if ch32 else "F12 to F3, L3 to L12"),
        ("C1    /    100 nF ceramic", "M11 to M9    /    supply" if ch32 else "E4 to E6    /    supply"),
        ("C2    /    100 nF ceramic", "N6 to N5    /    reset" if ch32 else "N10 to N11    /    reset"),
        ("VDD and VSS", "L11 +5 V    /    L9 GND")
        if ch32
        else ("R3 / R4    /    330 ohm", "D4 to D1  /  C4 to C1"),
        ("R1 / R2    /    1 k ohm", "N7 to Q7  /  N4 to Q4"),
        ("C3 / C4    /    10 nF", "Q8 to Q9  /  Q3 to Q2"),
        ("C5 / C6    /    10 uF", "S9+ to T9-  /  S2+ to T2-"),
        ("J2    /    5 V input", "I1 +5 V   /   J1 GND"),
        ("J3    /    TRS pigtail", "T4 R   /   T5 GND   /   T6 L"),
        ("J4    /    WCH-LinkE", "D1 +5 V   /   E1 GND")
        if ch32
        else ("J4    /    ISP header", "F14 +5 V   /   G14 GND"),
        ("Programming pins", "F1 SWIO   /   G1 NRST")
        if ch32
        else ("MCU serial pins", "H14 TX   /   I14 RX"),
        ("SW1    /    normally open", "R11 to R13    /    5.08 mm"),
    ]
):
    entry(139, 55 + 14.7 * i, a, b)
label(13, 241, "PARTS THAT FIT", 10, teal, True)
for i, t in enumerate(
    [
        "Use a two-sided board with isolated plated holes. Select small axial resistors with bodies up to 6 x 2 mm.",
        "Use ceramic capacitors with 2.54 mm lead spacing, except C1 at 5.08 mm. Use 10 V or higher ratings.",
        "Use 10 uF radial capacitors up to 5 mm in diameter. Put the positive leads in row S. Use 2.54 mm headers.",
        "Wire J3 to a panel jack. Connect L to tip, R to ring and ground to sleeve. Use a line input or powered speakers.",
        "Reference names and hole names can coincide. For example, the ground pin of connector J2 goes in hole J1.",
    ]
):
    label(13, 249 + i * 5.4, t, 9.1)
c.showPage()
page(
    "Fit check and cutting guide",
    "Print this page at 100% on A4 paper. Turn off Fit to page. Measure the scale bar before you use the outlines.",
)
frame(19, 65, 1, axis=False)

for h in set(holes) & nets.keys():
    dot(*pos(h), 0.55, teal)
for h in (parts["U1"]["1"], "S2", "S9"):
    dot(*pos(h), 0.64, orange)
for i in range(1, 14):
    dot(*pos(cup(i)), 0.51, ink)
for i in range(14, 26):
    dot(*pos((cup(i)[0], -4.34)), 0.51, muted)
label(39, 55, "1:1    /    TOP", 9, teal, True, True)
label(39, 132, "40 x 60 mm", 9, ink, True, True)
x, y = 83, 76
box(x, y, 25.4, 18, pale)
for i, h in parts["U1"].items():
    u, v = pt(h)
    dot(x + u - 7.3, y + v - 17.19, 0.6, orange if i == "1" else ink)
label(95, 69, "1:1    /    U1", 9, teal, True, True)
label(95, 102, "15.24 mm across", 9, ink, True, True)
label(95, 108, "22.86 mm along", 9, ink, True, True)
for j in range(10):
    box(138 + 5 * j, 81, 5, 3, ink if j % 2 == 0 else teal)
label(163, 76, "50 mm", 10, ink, True, True)
label(163, 92, "Check with a ruler", 9, muted, False, True)
label(76, 124, "Orange marks U1 pin 1 and the positive leads of C5 and C6.", 9, muted)
line((13, 140), (197, 140), 0.3, teal)
label(13, 151, "STOCK BOARD    /    NO CUT REQUIRED", 11, teal, True)
for i, t in enumerate(
    [
        "Select a 40 x 60 mm board with 14 columns and 20 rows. Check the printed holes against your board.",
        "The distance between hole centers A1 and A14 is 33.02 mm. From A1 to T1 it is 48.26 mm.",
        "The edge pad shape and the mounting holes vary. Use the factory edge. Do not drill or cut through its pads.",
        "If you cut a larger board, retain 12 isolated fingers centered over A2 through A13. Keep the full grid.",
        "Allow at least 2 mm beyond the outer hole centers. The 40 x 60 outline assumes the grid is centered.",
    ]
):
    label(13, 160 + i * 6, t, 9.4)
label(13, 199, "ADAPTER AND CONNECTOR", 11, teal, True)
for i, t in enumerate(
    [
        "Use the 0.65 mm face of the adapter. Check that its two rows fit F and L before you solder the headers.",
        "The DB25 cup pitch is 2.77 mm. Center pins 1 through 12 over the fingers. Pin 13 extends to the left.",
        "Leave about 1.5 mm between the cup ends and the board. Use flexible links. Do not force cups onto pads.",
        "Support the DB25 by its flange in a panel or bracket. The wires and edge pads cannot take insertion force.",
        "The assembled plug extends beyond the board. The enclosure for the original PCB does not fit this version.",
    ]
):
    label(13, 208 + i * 6, t, 9.4)
label(13, 248, "BEFORE YOU SOLDER", 10, orange, True)
label(
    13,
    257,
    "Check that adjacent fingers are isolated. If a finger connects to a hole, confirm that it is the intended A hole.",
    9.2,
)
label(
    13,
    263,
    "If a finger connects to the wrong hole or a common rail, skip all fingers. Wire the upper signal cups to row A.",
    9.2,
)
c.showPage()
page(
    "DB25 fan-out",
    "Check the numbers molded into the male connector. Both views show the wire ends. Leave 13 and 15 open.",
)
for j in range(2):
    y = 73 + 99 * j
    label(
        13,
        y - 21,
        ["TOP    /    ROW A    /    EDGE FINGERS", "UNDERSIDE    /    ROW B    /    INSULATED JUMPERS"][
            j
        ],
        10,
        teal,
        True,
    )
    x = 22
    s = 4.1
    box(x, y, 40 * s, 12 * s, pale, 2)

    def pos(a, x=x, y=y, s=s, j=j):
        u, v = pt(a) if isinstance(a, str) else a
        return x + s * (40 - u if j else u), y + s * v

    scale = s
    for i in range(1, 15):
        for row in "AB":
            dot(*pos(row + str(i)), 2.65, "#B0C4C3")
        label(pos("A" + str(i))[0], y + 55, i, 8, muted, True, True)
    for i in range(1, 13):
        box(pos(edge(i))[0] - 3.9, y + 2.5, 7.8, 11.4, "#A9BCBD", 0.7)
    for i in range(14, 26) if j else range(1, 14):
        color = orange if i in unused else ink if i >= 18 else teal
        h = parts["J1"].get(str(i))
        if i not in unused:
            if j:
                route(cup(i), h, color)
            else:
                route(cup(i), edge(i), color)
                route(edge(i), h, color)
            tag(h, i, color)
        tag(cup(i), i, color)
    label(
        13,
        y + 64,
        [
            "Connect pins 1 to 10 to the fingers above A13 through A4. Connect each finger to its hole."
            if ch32
            else "Use 12 short links to the fingers and 12 to row A. Skip a link if the pad already connects to its hole.",
            "Insulate each link over row A. Pin 14 goes to B12. Skip B11. Join B1 through B8 for the ground return.",
        ][j],
        9.3,
    )
    label(
        13,
        y + 70,
        [
            "Pin 1 goes to A13. Pin 10 goes to A4. Insulate cups 11, 12, 13 and 15."
            if ch32
            else "Pin 1 goes to A13. Pin 12 goes to A2. Leave A1 and A14 free. Insulate the unused cup 13.",
            "Turn the board left to right with the connector at the top. Column 1 is now on the right.",
        ][j],
        9.3,
    )
label(
    13,
    256,
    "Check continuity from each plug pin to its assigned hole. Check neighboring pins for bridges.",
    10,
    ink,
    True,
)
label(
    13,
    264,
    "Use the finished cup locations as the guide. The drawing shows the nominal pitch and a short wire gap.",
    9,
    muted,
)
c.showPage()
for g, (title, _) in enumerate(groups):
    page(title, "Solder side. Flip left to right. Keep the DB25 at the top. Column 1 is on the right.")
    frame(17, 55, 2.83, True)
    label(73, 51, "DB25    /    UNDERSIDE", 9, teal, True, True)
    for h in nets:
        dot(*pos(h), 1.25, "#799792")
    selected = [w for w in wires if w[0] == g]
    for _, n, a, k, path in selected:
        col = red if n == "+5V" else ink if n == "GND" else [ink, blue, violet, teal][g]
        for u, v in pairwise(path):
            route(u, v, col, 0.39)
    label(136, 54, "ID     FROM     TO       mm    NET", 8, muted, True)
    for i, (_, n, a, k, path) in enumerate(selected, 1):
        col = red if n == "+5V" else ink if n == "GND" else [ink, blue, violet, teal][g]
        for h in (a, k):
            tag(h, h, col, 1.08)
        y = 55 + i * 8.05
        for X, t in zip(
            (136, 144, 157, 167, 177),
            (
                i,
                a,
                k,
                length(path),
                n.replace("LPT_", "")
                .replace("AUD_", "")
                .replace("PA14_STAT", "STAT")
                .replace("BTN_MODE", "MODE"),
            ),
        ):
            label(X, y, t, 7.6, col, True)
    label(13, 243, "WORKSHOP NOTES", 10, teal, True)
    notes = [
        [
            "For links 1 to 7, cut one 30 mm ground wire. Solder B1 through B8. Use R5 for the audio return.",
            "Keep the leads from M11 to L11 and M9 to L9 short. R11 connects MODE to ground."
            if ch32
            else "Keep E4 to F4 and E6 to F6 short. Keep the audio return separate from the DB25 return up to F6.",
        ],
        [
            "F1 connects to PD1 on F5. G1 connects to reset on L6. Use one power supply."
            if ch32
            else "H14 is MCU TX and I14 is MCU RX. Cross TX and RX at the serial adapter. Disconnect DB25 for programming.",
            "Check D0 at L12. Check D1 through D7 at F12 through F6."
            if ch32
            else "Check each data line to its U1 pin. Route D0 and D1 along the side of the adapter.",
        ],
        [
            "Connect ACK to L7. Leave BUSY and PE open. Omit R3 and R4."
            if ch32
            else "Before fitting U1, check for 330 ohms from L3 to A3 and from L3 to A2.",
            "SW1 connects PA2 to ground when you press MODE. C2 connects N6 to ground at N5."
            if ch32
            else "SW1 connects R13 to +5 V at R11 only when pressed. C2 connects N10 to ground at N11.",
        ],
        [
            "T4 is the right channel. T6 is the left channel. Connect T5 to the jack sleeve. Keep the cable short.",
            "Before power-up check that +5 V and GND have no short. Use one supply. Start with the DB25 unplugged.",
        ],
    ][g]
    for i, t in enumerate(
        notes
        + ["Use insulated wire. Only labeled endpoints connect. The lengths include trimming allowance."]
    ):
        label(13, 251 + 6 * i, t, 9.2)
    c.showPage()
c.save()
doc = pymupdf.open(pdf)
for i, name in enumerate(["placement", "template", "connector", "supply", "data", "control", "audio"]):
    doc[i].get_pixmap(matrix=pymupdf.Matrix(2, 2)).save(str(out / (name + ".png")))
