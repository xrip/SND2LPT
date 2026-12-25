"""Generate the SND2LPT case in KiCad STEP coordinates, in mm."""

import json
import sys
from pathlib import Path

import cadquery as cq
import trimesh

OUT = Path(__file__).resolve().parent
# The board top is at Z=1.6. KiCad Y increases towards the audio jack.
FLOOR, SEAM, CEILING, TOP = -4.4, -2.5, 10.95, 12.75
LEFT, RIGHT = 0.35, 43.65
Y_MIN, Y_LEN = -3.75, 46.5
CLIPS = (10, 29)


def box(x, y, z, length, width, height):
    return (
        cq.Workplane()
        .box(length, width, height, centered=False)
        .translate((x, -y - width, z))
    )


def blank(z, height):
    return box(LEFT, Y_MIN, z, RIGHT - LEFT, Y_LEN, height).edges("|Z").fillet(2.8)


def opposite(part):
    return part.mirror("XZ", (0, -19.5, 0))


def tray():
    base = blank(FLOOR, SEAM - FLOOR).faces("<Z").edges().chamfer(0.65)
    # 1.32 mm beams slice as 3 clean perimeters on a 0.4 mm nozzle.
    side = box(3, -1.72, SEAM, 37.6, 1.32, 11.9)
    for x in CLIPS:
        side = side.cut(box(x - 4.5, -2.1, SEAM, 9, 3.2, 13))
        # A relieved beam can flex inward without pushing on the PCB edge.
        beam = box(x - 3.2, -1.72, SEAM, 6.4, 1.32, 11.9)
        # Inner root gusset below the PCB reduces PLA layer-line snap risk.
        gusset = (
            cq.Workplane("YZ", origin=(x - 3.2, 0, 0))
            .polyline([(0.40, SEAM), (-0.45, SEAM), (0.40, SEAM + 1.3)])
            .close()
            .extrude(6.4)
        )
        tooth = (
            cq.Workplane("YZ", origin=(x - 2.9, 0, 0))
            .polyline([(1.62, 5.7), (2.65, 7.0), (2.65, 7.55), (1.62, 9.3)])
            .close()
            .extrude(5.8)
        )
        side = side.union(beam).union(gusset).union(tooth)
    for x, length in [(3, 3), (14.5, 10), (33.5, 7.1)]:
        side = side.union(box(x, -0.5, SEAM, length, 1.7, -SEAM))
    base = base.union(side).union(opposite(side))
    base = base.union(box(LEFT, 0, SEAM, 1.65, 39, 0.95))
    base = base.union(box(42, 0, SEAM, 1.65, 13.5, 1.4))
    return base.union(box(42, 25.4, SEAM, 1.65, 12.0, 2.9))


def lid():
    shell = blank(SEAM + 0.2, TOP - SEAM - 0.2).faces(">Z").edges().chamfer(0.9)
    # 1.65 mm Y walls match the X walls (4 perimeters on a 0.4 mm nozzle).
    cavity = box(2.05, -2.1, SEAM, 39.95, 43.2, CEILING - SEAM)
    shell = shell.cut(cavity.edges("|Z").fillet(1.2))
    # All connector slots open to the seam so the lid lifts straight off.
    for x, y, w, high in [
        (-1, -0.5, 40, 3.6),
        (40, -0.7, 15, 10.35),
        (40, 24.9, 13, 8.5),
    ]:
        opening = box(x, y, SEAM, 6, w, high - SEAM).edges("|X and >Z").fillet(1)
        shell = shell.cut(opening)
    for x in CLIPS:
        # The lid prints upside down. The two slopes close the window without a bridge.
        slot = (
            cq.Workplane("XZ", origin=(x, 4.2, 0))
            .polyline([(-3.6, 8.9), (3.6, 8.9), (3.6, 6.9), (0, 2.7), (-3.6, 6.9)])
            .close()
            .extrude(3.2)
        )
        shell = shell.cut(slot).cut(opposite(slot))
    # Small seam pry notch between clips for opening without stressing all four tabs.
    shell = shell.cut(box(17.5, Y_MIN - 0.1, SEAM + 0.1, 4.0, 1.2, 0.9))
    for x in [4, 18, 36]:
        rib = box(x, 37.75, 1.92, 2, 1.25, CEILING - 1.92)
        shell = shell.union(rib)
        if x < 30:
            shell = shell.union(opposite(rib))
    # The jack body registers the board along X without extra PCB holes.
    pillar = box(28.5, 28.3, 2.1, 1.55, 1.8, CEILING - 2.1)
    pillar_root = (
        cq.Workplane("XY", origin=(29.275, -29.2, CEILING))
        .rect(3.0, 3.2)
        .workplane(offset=-2.4)
        .rect(1.55, 1.8)
        .loft()
    )
    shell = shell.union(pillar).union(pillar_root)
    # Recessed top label (0.6 mm deep) prints face-down without supports or stencil bridges.
    label = (
        cq.Workplane("XY", origin=(22.0, -19.5, TOP + 0.05))
        .text(
            "SND2LPT",
            fontsize=7.8,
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
    for y in (12.8, 26.2):
        bar = (
            cq.Workplane("XY", origin=(22.0, -y, TOP - 0.5))
            .slot2D(28.9, 0.9)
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
    # These are clearance envelopes, not a particular cable or breakout model.
    checks = {
        "USB cable grip": box(41.55, 0.3, -0.8, 12, 13, 8).val(),
        "USB breakout": box(27.7, 0.8, 1.6, 14, 12, 8).val(),
    }
    for board in sys.argv[1:]:
        assembly = cq.importers.importStep(board)
        for i, solid in enumerate(assembly.solids().vals()):
            checks[f"{board} solid {i}"] = solid
    verify(parts, checks)
    assembly = cq.Assembly(name="SND2LPT")
    placement = {}
    plate = trimesh.Scene()
    layout = {
        "base": (0, 0, "#263340"),
        "lid": (50, 0, "#EADFC6"),
    }
    for name, part in parts.items():
        x, y, color = layout[name]
        assembly.add(part, name=name, color=cq.Color(color))
        angle = 180 if name == "lid" else 0
        if angle:
            part = part.rotate((0, 0, 0), (1, 0, 0), angle)
        bounds = part.val().BoundingBox()
        path = OUT / (name + ".stl")
        # The viewer reverses these print transforms in STEP coordinates.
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
    assembly.export(str(OUT / "SND2LPT.step"))
    (OUT / "placement.json").write_text(json.dumps(placement, indent=2) + "\n")


if __name__ == "__main__":
    main()
