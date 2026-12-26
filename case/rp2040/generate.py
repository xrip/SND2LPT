"""Generate the universal SND2LPT RP2040 case in KiCad STEP coordinates, in mm.

One enclosure fits the 65 x 42 mm RP2040 PCB for both mutually exclusive output
variants (GY-PCM5102 I2S jack on the bottom edge or J2 PWM jack on the right edge)
with modules soldered on standard 2.54 mm male pin headers.
"""

import json
import sys
from pathlib import Path

import cadquery as cq
import trimesh

OUT = Path(__file__).resolve().parent
# PCB bottom is Z=0, top is Z=1.6. KiCad Y increases towards the audio jack.
FLOOR, SEAM, CEILING, TOP = -4.4, -2.5, 13.4, 15.2
LEFT, RIGHT = 0.35, 67.15
Y_MIN, Y_LEN = -3.75, 49.5
Y_MID = 21.0
CLIPS = (16.0, 40.0)

# Cutout spans for the bottom GY-PCM5102 jack (centered at X=56.9).
I2S_X0, I2S_LEN = 50.4, 13.0


def box(x, y, z, length, width, height):
    return (
        cq.Workplane()
        .box(length, width, height, centered=False)
        .translate((x, -y - width, z))
    )


def blank(z, height):
    return box(LEFT, Y_MIN, z, RIGHT - LEFT, Y_LEN, height).edges("|Z").fillet(2.8)


def opposite(part):
    return part.mirror("XZ", (0, -Y_MID, 0))


def clip_rail(x_start, x_end, ledges):
    """Build one side rail along y_kicad=0 with two relieved snap-fit beams."""
    side = box(x_start, -1.72, SEAM, x_end - x_start, 1.32, 13.4)
    for x in CLIPS:
        side = side.cut(box(x - 4.5, -2.1, SEAM, 9.0, 3.2, 14.5))
        beam = box(x - 3.2, -1.72, SEAM, 6.4, 1.32, 13.4)
        gusset = (
            cq.Workplane("YZ", origin=(x - 3.2, 0, 0))
            .polyline([(0.40, SEAM), (-0.45, SEAM), (0.40, SEAM + 1.3)])
            .close()
            .extrude(6.4)
        )
        tooth = (
            cq.Workplane("YZ", origin=(x - 2.9, 0, 0))
            .polyline([(1.62, 7.2), (2.65, 8.5), (2.65, 9.05), (1.62, 10.8)])
            .close()
            .extrude(5.8)
        )
        side = side.union(beam).union(gusset).union(tooth)
    for x, length in ledges:
        side = side.union(box(x, -0.5, SEAM, length, 1.7, -SEAM))
    return side


def tray():
    base = blank(FLOOR, SEAM - FLOOR).faces("<Z").edges().chamfer(0.65)
    # Top rail runs full width; bottom rail stops before the GY-PCM5102 jack cutout.
    top_rail = clip_rail(3.0, 63.5, [(3.0, 6.0), (23.0, 10.0), (47.0, 16.0)])
    bot_rail = clip_rail(3.0, 49.8, [(3.0, 6.0), (23.0, 6.8), (47.0, 2.8)])
    base = base.union(top_rail).union(opposite(bot_rail))
    # Left end lip clears DB25 solder cups (Z >= -0.95).
    base = base.union(box(LEFT, 0.0, SEAM, 1.65, 42.0, 0.95))
    # Right end lip sits only inside the USB-C opening (y=5.4..19.5) to clear the lid wall.
    return base.union(box(65.5, 5.6, SEAM, 1.65, 13.7, 3.0))


def lid():
    shell = blank(SEAM + 0.2, TOP - SEAM - 0.2).faces(">Z").edges().chamfer(0.9)
    cavity = box(2.05, -2.1, SEAM, 63.45, 46.2, CEILING - SEAM)
    shell = shell.cut(cavity.edges("|Z").fillet(1.2))
    # Left DB25, right USB-C, and right PWM 3.5 mm jack openings open to the seam.
    for x, y, w, high in [
        (-1.0, -0.5, 43.0, 3.8),
        (63.5, 5.4, 14.1, 11.8),
        (63.5, 27.5, 13.0, 9.8),
    ]:
        opening = box(x, y, SEAM, 6.0, w, high - SEAM).edges("|X and >Z").fillet(1.0)
        shell = shell.cut(opening)
    # Bottom GY-PCM5102 3.5 mm jack opening opens to the seam.
    i2s_open = (
        box(I2S_X0, 41.5, SEAM, I2S_LEN, 6.0, 12.8 - SEAM)
        .edges("|Y and >Z")
        .fillet(1.0)
    )
    shell = shell.cut(i2s_open)
    for x in CLIPS:
        # Sloped top prints upside down without bridging or supports.
        slot = (
            cq.Workplane("XZ", origin=(x, 4.2, 0))
            .polyline([(-3.6, 10.4), (3.6, 10.4), (3.6, 8.4), (0, 4.2), (-3.6, 8.4)])
            .close()
            .extrude(3.2)
        )
        shell = shell.cut(slot).cut(opposite(slot))
    # Seam pry notch between the top clips.
    shell = shell.cut(box(26.0, Y_MIN - 0.1, SEAM + 0.1, 4.0, 1.2, 0.9))
    # Hold-down ribs sit in component-free zones shared by both output variants.
    for x, y, length, width in [
        (6.0, 0.0, 2.5, 1.25),
        (6.0, 40.75, 2.5, 1.25),
        (24.0, 40.75, 3.0, 1.25),
    ]:
        shell = shell.union(box(x, y, 1.92, length, width, CEILING - 1.92))
    # Right-mid pillar sits between U1 (y<=23.86), J2 (y>=28.0), and U2 (X<=62.2).
    pillar = box(63.2, 24.6, 2.1, 1.6, 2.6, CEILING - 2.1)
    pillar_root = (
        cq.Workplane("XY", origin=(64.0, -25.9, CEILING))
        .rect(2.8, 3.6)
        .workplane(offset=-2.4)
        .rect(1.6, 2.6)
        .loft()
    )
    shell = shell.union(pillar).union(pillar_root)
    # Recessed top labels (0.6 mm deep) print face-down without supports.
    for text, y_pos, size in [("SND2LPT", 17.5, 8.2), ("RP2040", 26.2, 5.4)]:
        label = (
            cq.Workplane("XY", origin=(33.75, -y_pos, TOP + 0.05))
            .text(
                text,
                fontsize=size,
                distance=-0.65,
                font="Arial",
                kind="bold",
                halign="center",
                valign="center",
                combine=False,
            )
        )
        for solid in label.solids().vals():
            shell = shell.cut(solid)
    for y in (10.5, 31.8):
        bar = (
            cq.Workplane("XY", origin=(33.75, -y, TOP - 0.5))
            .slot2D(38.0, 0.9)
            .extrude(0.6)
        )
        shell = shell.cut(bar)
    return shell


def verify(parts, checks):
    for name, part in parts.items():
        assert part.val().isValid() and len(part.solids().vals()) == 1, name
        for other, shape in checks.items():
            volume = part.val().intersect(shape).Volume()
            if volume > 0.001:
                raise ValueError(f"{name} intersects {other} by {volume:.4f} mm³")
        checks[name] = part.val()


def main():
    parts = {"base": tray(), "lid": lid()}
    # Clearance envelopes for parts absent from the KiCad STEP export and for plugs.
    checks = {
        "C3 radial cap": cq.Workplane("XY", origin=(49.2, -29.0, 1.6)).circle(2.6).extrude(8.6).val(),
        "C4 radial cap": cq.Workplane("XY", origin=(49.2, -37.5, 1.6)).circle(2.6).extrude(8.6).val(),
        "GY-PCM5102 header": box(30.2, 25.4, -1.6, 2.6, 15.3, 7.4).val(),
        "GY-PCM5102 PCB": box(30.2, 24.6, 4.14, 32.0, 17.0, 1.6).val(),
        "GY-PCM5102 jack": box(53.5, 34.0, 5.74, 6.8, 9.8, 5.66).val(),
        "USB-C plug": box(65.0, 5.9, 3.5, 12.0, 13.1, 7.7).val(),
        "PWM 3.5mm plug": box(65.0, 28.5, -0.9, 12.0, 11.0, 10.0).val(),
        "I2S 3.5mm plug": box(51.4, 42.5, 3.2, 11.0, 12.5, 9.2).val(),
    }
    for board in sys.argv[1:]:
        assembly = cq.importers.importStep(board)
        for i, solid in enumerate(assembly.solids().vals()):
            checks[f"{board} solid {i}"] = solid
    verify(parts, checks)
    assembly = cq.Assembly(name="SND2LPT-RP2040")
    placement = {}
    plate = trimesh.Scene()
    layout = {
        "base": (0, 0, "#263340"),
        "lid": (75, 0, "#EADFC6"),
    }
    for name, part in parts.items():
        x, y, color = layout[name]
        assembly.add(part, name=name, color=cq.Color(color))
        angle = 180 if name == "lid" else 0
        if angle:
            part = part.rotate((0, 0, 0), (1, 0, 0), angle)
        bounds = part.val().BoundingBox()
        path = OUT / (name + ".stl")
        offset = [bounds.xmin, bounds.ymin, bounds.zmin]
        placement[name] = {
            "offset": [round(v, 5) for v in offset],
            "angle": angle,
            "color": color,
        }
        oriented = part.translate(tuple(-v for v in offset)).val()
        oriented.exportStl(str(path), tolerance=0.01, angularTolerance=0.12)
        mesh = trimesh.load_mesh(path)
        print(name, mesh.extents, mesh.is_volume, mesh.body_count, flush=True)
        assert mesh.is_volume and mesh.body_count == 1
        mesh.units = "mm"
        plate.add_geometry(
            mesh.apply_translation([x, y, 0]), geom_name=name, node_name=name
        )
    plate.export(OUT / "print.3mf")
    assembly.export(str(OUT / "SND2LPT-RP2040.step"))
    (OUT / "placement.json").write_text(json.dumps(placement, indent=2) + "\n")


if __name__ == "__main__":
    main()
