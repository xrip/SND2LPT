"""Generate the py32vox case in KiCad STEP coordinates, in mm."""

import json
import sys
from pathlib import Path

import cadquery as cq
import trimesh

universal = "--universal" in sys.argv
OUT = Path(__file__).resolve().parent
if universal:
    OUT = OUT / "universal"
    OUT.mkdir(exist_ok=True)
# The board top is at Z=1.6. KiCad Y increases towards the audio jack.
FLOOR, SEAM, CEILING, TOP = -4.4, -2.5, 10.95, 12.75
LEFT, RIGHT = 0.35, 43.65
BUTTON = (35.85, -18.25)
SW_HEIGHT = 5.9
CLIPS = (10, 29)
PLAY = 0.50


def box(x, y, z, length, width, height):
    return (
        cq.Workplane()
        .box(length, width, height, centered=False)
        .translate((x, -y - width, z))
    )


def cylinder(radius, z, height):
    return cq.Workplane(origin=(*BUTTON, z)).circle(radius).extrude(height)


def blank(z, height):
    return box(LEFT, -3.55, z, RIGHT - LEFT, 46.1, height).edges("|Z").fillet(2.8)


def opposite(part):
    return part.mirror("XZ", (0, -19.5, 0))


def tray():
    base = blank(FLOOR, SEAM - FLOOR).faces("<Z").edges().chamfer(0.65)
    side = box(3, -1.65, SEAM, 37.6, 1.20, 11.9)
    for x in CLIPS:
        side = side.cut(box(x - 4.5, -2, SEAM, 9, 3, 13))
        # A relieved beam can flex inward without pushing on the PCB edge.
        beam = box(x - 3.2, -1.65, SEAM, 6.4, 1.2, 11.9)
        tooth = (
            cq.Workplane("YZ", origin=(x - 2.9, 0, 0))
            .polyline([(1.55, 5.7), (2.65, 7.0), (2.65, 7.55), (1.55, 9.3)])
            .close()
            .extrude(5.8)
        )
        side = side.union(beam.union(tooth))
    for x, length in [(3, 3), (14.5, 10), (33.5, 7.1)]:
        side = side.union(box(x, -0.5, SEAM, length, 1.7, -SEAM))
    base = base.union(side).union(opposite(side))
    if not universal:
        base = base.union(box(34.5, 17, SEAM, 2.7, 2.5, -SEAM))
    base = base.union(box(LEFT, 0, SEAM, 1.65, 39, 0.95))
    base = base.union(box(42, 0, SEAM, 1.65, 13.5, 1.4))
    return base.union(box(42, 25.4, SEAM, 1.65, 12.0, 2.9))


def lid():
    shell = blank(SEAM + 0.2, TOP - SEAM - 0.2).faces(">Z").edges().chamfer(0.9)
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
            cq.Workplane("XZ", origin=(x, 4, 0))
            .polyline([(-3.6, 8.9), (3.6, 8.9), (3.6, 6.9), (0, 2.7), (-3.6, 6.9)])
            .close()
            .extrude(3)
        )
        shell = shell.cut(slot).cut(opposite(slot))
    for x in [4, 18, 36]:
        rib = box(x, 37.75, 2.05, 2, 1.25, CEILING - 2.05)
        shell = shell.union(rib)
        if x < 30:
            shell = shell.union(opposite(rib))
    # The jack body registers the board along X without extra PCB holes.
    shell = shell.union(box(28.5, 28.3, 2.1, 1.55, 1.8, CEILING - 2.1))
    if not universal:
        guide = SW_HEIGHT + 1.8
        shell = shell.union(cylinder(5.1, guide, CEILING - guide))
        shell = shell.cut(cylinder(3.2 + PLAY, guide - 0.1, TOP - guide + 1))
        # Flare the hole at the build plate to clear first-layer expansion.
        entry = cq.Solid.makeCone(3.2 + PLAY, 4.6, 1.1, (*BUTTON, TOP - 1.1))
        shell = shell.cut(entry)
    for i, h in enumerate([4, 8, 13, 7, 17, 21, 11, 5, 9, 14, 6]):
        vent = box(
            5.1 + i * 2.4, 19.5 - h / 2, CEILING - 0.1, 1.2, h, TOP - CEILING + 0.2
        )
        shell = shell.cut(vent.edges("|Z").fillet(0.58))
    return shell


def plunger():
    flange = cylinder(4.7, SW_HEIGHT, 1.4).faces("<Z").edges().chamfer(0.35)
    stem = cylinder(3.2, SW_HEIGHT + 1.4, TOP + 0.85 - SW_HEIGHT - 1.4)
    return flange.union(stem.faces(">Z").edges().chamfer(0.55))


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
    if not universal:
        parts["mode"] = plunger()
    # These are clearance envelopes, not a particular cable or breakout model.
    checks = {
        "USB cable grip": box(41.55, 0.3, -0.8, 12, 13, 8).val(),
        "USB breakout": box(27.7, 0.8, 1.6, 14, 12, 8).val(),
    }
    boards = [arg for arg in sys.argv[1:] if arg != "--universal"]
    if boards:
        checks.update(
            {
                f"PCB solid {i}": s
                for i, s in enumerate(
                    cq.importers.importStep(boards[0]).solids().vals()
                )
            }
        )
    verify(parts, checks)
    assembly = cq.Assembly(name="py32vox")
    placement = {}
    plate = trimesh.Scene()
    layout = {
        "base": (0, 0, "#263340"),
        "lid": (50, 0, "#EADFC6"),
        "mode": (42, 53, "#F06429"),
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
    assembly.export(str(OUT / "py32vox.step"))
    (OUT / "placement.json").write_text(json.dumps(placement, indent=2) + "\n")


if __name__ == "__main__":
    main()
