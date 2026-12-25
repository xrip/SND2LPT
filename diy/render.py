"""Blender 4.5 model of the hand-wired version. Units are millimetres."""

import math
import sys

import bpy as b
from layout import board, ch32, chip, cup, edge, nets, out, parts, pt, unused, wires
from mathutils import Vector

viewer = "--viewer" in sys.argv
b.ops.wm.read_factory_settings(use_empty=True)
scene = b.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 20
scene.cycles.use_denoising = True
scene.render.resolution_x = 1540
scene.render.resolution_y = 1480
scene.render.resolution_percentage = 100
scene.world = b.data.worlds.new("Studio")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.71, 0.87, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.7
scene.view_settings.look = "AgX - Medium High Contrast"


def mat(name, c, metal=0):
    m = b.data.materials.new(name)
    m.use_nodes = True
    s = m.node_tree.nodes["Principled BSDF"]
    s.inputs["Base Color"].default_value = (*c, 1)
    s.inputs["Metallic"].default_value = metal
    s.inputs["Roughness"].default_value = 0.32
    return m


silver = mat("Nickel", (0.62, 0.66, 0.69), 0.84)
tin = mat("Solder", (0.6, 0.61, 0.64), 0.66)
gold = mat("Brass", (0.88, 0.5, 0.08), 0.76)
pcb = mat("FR4", (0.009, 0.18, 0.075))
green = mat("Adapter", (0.01, 0.33, 0.145))
black = mat("Nylon", (0.012, 0.014, 0.021))
white = mat("Silk", (0.93, 0.94, 0.9))
orange = mat("Ceramic", (0.87, 0.24, 0.009))
blue = mat("Metal film", (0.055, 0.38, 0.66))
navy = mat("Electrolytic", (0.013, 0.033, 0.083))
red = mat("Supply", (0.81, 0.019, 0.012))
purple = mat("Status", (0.39, 0.08, 0.6))
yellow = mat("Signals", (0.96, 0.55, 0.018))
cyan = mat("Audio", (0.02, 0.62, 0.61))


def obj(data, m):
    o = b.data.objects.new(data.name, data)
    scene.collection.objects.link(o)
    o["part"] = part
    if not data.materials:
        data.materials.append(m)
    return o


cache = {}


def shape(p, sz, m, r=0, rounds=0):
    key = (sz, m, r, rounds)
    if key not in cache:
        n = rounds or 4
        v = []
        for z in (-1, 1):
            for i in range(n):
                a = 2 * math.pi * i / n
                x, y = (math.cos(a), math.sin(a)) if rounds else [(1, 1), (-1, 1), (-1, -1), (1, -1)][i]
                v.append((x * sz[0] / 2, y * sz[1] / 2, z * sz[2] / 2))
        fs = [tuple(reversed(range(n))), tuple(range(n, 2 * n))] + [
            (i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)
        ]
        mesh = b.data.meshes.new(m.name)
        mesh.from_pydata(v, [], fs)
        cache[key] = mesh
    o = obj(cache[key], m)
    o.location = p[0], -p[1], p[2]
    if r:
        bevel = o.modifiers.new("Edge", "BEVEL")
        bevel.width = r
        bevel.segments = 2 if viewer else 3
        o.modifiers.new("Normals", "WEIGHTED_NORMAL")
    return o


def cyl(x, y, z, d, h, m, r=0):
    return shape((x, y, z), (d, d, h), m, r, 16 if viewer else 32)


def line(path, m, r=0.26):
    d = b.data.curves.new("Lead", "CURVE")
    d.dimensions = "3D"
    d.bevel_depth = r
    d.bevel_resolution = 1 if viewer else 3
    sp = d.splines.new("POLY")
    sp.points.add(len(path) - 1)
    for a, (x, y, z) in zip(sp.points, path):
        a.co = (x, -y, z, 1)
    return obj(d, m)


def label(x, y, z, string, size=1, m=white, angle=0):
    d = b.data.curves.new("Print", "FONT")
    d.body = string
    d.size = size
    d.align_x = "CENTER"
    d.align_y = "CENTER"
    o = obj(d, m)
    o.location = x, -y, z
    o.rotation_euler.z = angle


def hole(x, y, z, d=1.85):
    cyl(x, y, z, d, 0.05, tin)
    cyl(x, y, z, 0.98, 0.065, black)


part = "core"
shape((20, 30, -0.8), (40, 60, 1.6), pcb, 0.22)
for i in range(14):
    for j in range(20):
        p = pt(chr(65 + j) + str(i + 1))
        hole(*p, 0)
        hole(*p, -1.6)
    label(p[0], 4.15, 0.05, str(i + 1), 0.9)
for j in range(20):
    label(1.5, pt(chr(65 + j) + "1")[1], 0.04, chr(65 + j), 1)
for x in (3.5, 36.5):
    for y in (2.75, 57.25):
        for z in (0, -1.6):
            cyl(x, y, z, 2.7, 0.08, black)
for i in range(1, 13):
    x, y = edge(i)
    for z in (0, -1.6):
        for v in (y, 60 - y):
            shape((x, v, z), (1.9, 2.85, 0.1), tin, 0.045)
part = "J1"
# Male D-sub plug. Pin 1 is on the right when viewed over the board.
cx = cup(7)[0] + 1.3843
shape((cx, -8, -0.8), (53, 1.1, 12.6), silver, 0.5)
shape((cx, -5.7, -0.8), (39.6, 4, 9.1), black, 0.7)
for side in (-1, 1):
    x = cx + side * 23.52
    for y in (-8.59, -7.41):
        cyl(x, y, -0.8, 3.1, 0.08, black).rotation_euler.x = math.pi / 2


def shell(w, h, y1, y2, material):
    v = []
    for y in (y1, y2):
        for x, z in ((-w / 2, h / 2), (-w / 2 + 1.48, -h / 2), (w / 2 - 1.48, -h / 2), (w / 2, h / 2)):
            v.append((cx + x, -y, z - 0.8))
    me = b.data.meshes.new("D shell")
    me.from_pydata(
        v, [], [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)]
    )
    o = obj(me, material)
    mod = o.modifiers.new("Rolled", "BEVEL")
    mod.width = 0.65
    mod.segments = 4


shell(39.5, 8.4, -14.6, -8.5, silver)
shell(38.5, 7.55, -14.68, -13.2, black)
for i in range(1, 26):
    part = "J1"
    x, y = cup(i)
    z = 0.62 if i <= 13 else -2.22
    cyl(x, -14.84, z, 0.94, 1.4, gold, 0.19).rotation_euler.x = math.pi / 2
    cyl(x, -2.5, z, 1.32, 2.9, gold, 0.1).rotation_euler.x = math.pi / 2
    if i in unused:
        continue
    part = "links"
    a, c = pt(parts["J1"][str(i)])
    if i <= 12:
        line([(x, y, z), (a, 2, 0.33), (a, c, 0.25)], tin, 0.29)
        cyl(a, 2, 0.19, 1.34, 0.57, tin, 0.27)
        cyl(a, c, 0.17, 1.35, 0.51, tin, 0.22)
    else:
        line([(x, y, z), (a, 1, -3.3), (a, c - 1, -3.35), (a, c, -2)], black if i >= 18 else yellow, 0.32)
part = "adapter"
# Daughterboard and 0.65 mm leads.
X, Y = 20, pt("I1")[1]
for i, h in parts["U1"].items():
    x, y = pt(h)
    shape((x, y, 1.65), (2.47, 2.45, 2.55), black, 0.14)
    shape((x, y, 2.6), (0.61, 0.61, 5.32), gold, 0.05)
    cyl(x, y, 4.53, 1.72, 0.53, tin, 0.22)
    label(x, y + (1.8 if h.startswith("F") else -1.8), 4.44, i, 0.96)
shape((X, Y, 3.65), (25.4, 18, 1.5), green, 0.32)
for x, y in ((X - 8.8, Y - 4.65), (X + 8.8, Y + 4.65)):
    cyl(x, y, 4.42, 2.45, 0.08, black)
part = "U1"
shape((X, Y, 5.12), (6.5, 4.4, 1.24), black, 0.19)
for i in range(10):
    x = X + (4.5 - i) * 0.65
    for j in (-1, 1):
        shape((x, Y + j * 2.98, 4.46), (0.38, 1.5, 0.11), tin)
        line(
            [
                (x, Y + j * 2, 5.1),
                (x, Y + j * 2.47, 5.1),
                (x, Y + j * 2.74, 4.62),
                (x, Y + j * 3.46, 4.62),
            ],
            silver,
            0.14,
        )
        line([(x, Y + j * 3.5, 4.42), (X + (4.5 - i) * 2.54, Y + j * 7.6, 4.42)], pcb, 0.085)
label(X, Y, 5.76, chip[:8], 0.96)
dot_side = -1 if ch32 else 1
cyl(X + 2.66 * dot_side, Y - 1.6 * dot_side, 5.76, 0.5, 0.045, tin)
part = "adapter"
label(X - 8, Y, 4.45, "0.65 mm", 1.26)
label(X + 8, Y, 4.45, "SSOP20", 1.26)
part = "core"
label(18, 40.1, 0.045, board.upper(), 1.34, white)
for ref, pins in parts.items():
    if ref in ("U1", "J1"):
        continue
    part = ref
    a, b1 = [pt(h) for h in (next(iter(pins.values())), list(pins.values())[-1])]
    x, y = [(u + v) / 2 for u, v in zip(a, b1)]
    if ref.startswith("J"):
        for i, h in enumerate(pins.values()):
            p, q = pt(h)
            shape((p, q, 1.32), (2.5, 2.5, 2.54), red if nets[h] == "+5V" else black, 0.15)
            shape((p, q, 4.5), (0.64, 0.64, 8.9), gold, 0.1)
        continue
    for h in pins.values():
        cyl(*pt(h), 0.83, 0.48, 1.67, tin)
    if ref[0] == "R":
        line([(*a, 0.1), (*a, 1.6), (*b1, 1.6), (*b1, 0.1)], tin)
        axis = "y" if a[0] != b1[0] else "x"
        for k, l, m in [
            (0, 5.75, blue),
            (-1.95, 0.39, orange if axis == "y" else mat("Brown", (0.19, 0.05, 0.012))),
            (-1.19, 0.38, orange if axis == "y" else black),
            (-0.44, 0.38, mat("Multiplier", (0.2, 0.04, 0.01)) if axis == "y" else red),
            (1.8, 0.42, gold),
        ]:
            o = cyl(
                x + (k if axis == "y" else 0),
                y + (k if axis == "x" else 0),
                1.6,
                2 if k else 1.94,
                l,
                m,
                0.14 if not k else 0,
            )
            setattr(o.rotation_euler, axis, math.pi / 2)
    elif ref in ("C5", "C6"):
        cyl(x, y, 5, 4.65, 9.3, navy, 0.24)
        cyl(x, y, 9.65, 4.1, 0.09, silver)
        for a0 in (-1, 1):
            line([(x - 1.26, y + a0 * 1.26, 9.71), (x + 1.26, y - a0 * 1.26, 9.71)], black, 0.043)
        shape((x, y + 2.23, 5), (0.99, 0.22, 8.6), white, 0.08)
        for z in (2, 4, 6, 8):
            shape((x, y + 2.36, z), (0.64, 0.08, 0.16), black)
    elif ref == "SW1":
        shape((x, y, 1.8), (6.2, 5.8, 3.4), black, 0.3)
        shape((x, y, 3.58), (6.1, 5.7, 0.36), silver, 0.15)
        cyl(x, y, 4.6, 3.46, 2.6, orange, 0.3)
        label(x, y + 4, 0.07, "MODE", 1.36)
    else:
        shape((x, y, 3.3), (6 if ref == "C1" else 4.2, 1.66, 4.55), orange, 0.72)
for g, n, h, k, path in wires:
    part = ["supply", "data", "control", "audio"][g]
    z = -2.65 - 0.57 * g
    m = red if n == "+5V" else black if n == "GND" else [black, blue, purple, cyan][g]
    if h.startswith("B") and k.startswith("B"):
        line([(*path[0], -2.05), (*path[1], -2.05)], tin, 0.31)
        continue
    line([(*path[0], -1.9)] + [(x, y, z) for x, y in path] + [(*path[-1], -1.9)], m, 0.32)
part = "solder"
for h in nets:
    cyl(*pt(h), -1.91, 1.58, 0.84, tin, 0.38)


if viewer:
    from export_viewer import export

    export()
    sys.exit(0)


def point(o, t):
    o.rotation_euler = (Vector(t) - o.location).to_track_quat("-Z", "Y").to_euler()


for loc, size, power in [
    ((-42, -70, 86), 60, 97000),
    ((92, 5, 45), 48, 76000),
    ((5, 45, 33), 35, 46000),
    ((45, -16, -81), 70, 88000),
]:
    b.ops.object.light_add(type="AREA", location=loc)
    o = b.context.object
    o.data.shape = "DISK"
    o.data.size = size
    o.data.energy = power
    point(o, (20, -20, 0))
floor = shape((20, -20, -8), (600, 600, 1), mat("Ground", (0.055, 0.078, 0.114)))
b.ops.object.camera_add()
cam = b.context.object
scene.camera = cam
cam.data.type = "ORTHO"


def shoot(name, offset, scale):
    t = (20, -21, 1)
    cam.location = Vector(t) + Vector(offset)
    point(cam, t)
    cam.data.ortho_scale = scale
    scene.render.filepath = str((out / (name + ".png")).resolve())
    b.ops.render.render(write_still=True)


shoot("assembly", (51, -85, 105), 94)
floor.location.z = 12
shoot("underside", (-23, 44, -140), 94)
