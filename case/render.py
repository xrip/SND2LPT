"""Render the selected KiCad board with the shared enclosure in Blender 4.5."""

import json
import math
import sys
from pathlib import Path

import bpy as b
from mathutils import Vector

ch32 = "--ch32" in sys.argv
case = Path(__file__).resolve().parent
docs = case.parent / "docs"
out = docs / "ch32" if ch32 else case
model = docs / ("ch32/ch32vox.glb" if ch32 else "py32vox.glb")
universal = "--universal" in sys.argv
if universal:
    case = case / "universal"
    out = docs / "universal" / ("ch32" if ch32 else "py32")
    model = out / "board.glb"
placement = json.loads((case / "placement.json").read_text())
b.ops.wm.read_factory_settings(use_empty=True)
scene = b.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 24
scene.cycles.use_denoising = True
scene.render.resolution_x = 1380
scene.render.resolution_y = 1110
scene.render.resolution_percentage = 100
scene.world = b.data.worlds.new("soft")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.6, 0.67, 0.78, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Medium High Contrast"


def mat(name, col):
    m = b.data.materials.new(name)
    m.diffuse_color = (*col, 1)
    m.use_nodes = True
    n = m.node_tree.nodes.get("Principled BSDF")
    n.inputs["Base Color"].default_value = (*col, 1)
    n.inputs["Roughness"].default_value = 0.43
    return m


def point(o, target):
    o.rotation_euler = (Vector(target) - o.location).to_track_quat("-Z", "Y").to_euler()


def light(loc, size, power):
    b.ops.object.light_add(type="AREA", location=loc)
    o = b.context.object
    o.data.shape = "DISK"
    o.data.size = size
    o.data.energy = power
    point(o, (20, -20, 2))


light((-22, -55, 72), 40, 52000)
light((85, 15, 58), 50, 48000)
light((-26, 34, 32), 30, 48000)
b.ops.mesh.primitive_plane_add(size=700, location=(0, 0, -5.5))
plane = b.context.object
plane.data.materials.append(mat("surface", (0.093, 0.12, 0.16)))
b.ops.import_scene.gltf(filepath=str(model))
for o in b.context.selected_objects:
    if not o.parent:
        o.location *= 1000
        o.scale *= 1000


def part(name, clr):
    b.ops.wm.stl_import(filepath=str(case / (name + ".stl")))
    o = b.context.object
    info = placement[name]
    o.rotation_euler.x = -math.radians(info["angle"])
    o.location = o.rotation_euler.to_matrix() @ Vector(info["offset"])
    o.data.materials.append(mat(name, clr))
    bevel = o.modifiers.new("soft edges", "BEVEL")
    bevel.width = 0.085
    bevel.segments = 3
    bevel.harden_normals = True
    o.modifiers.new("normals", "WEIGHTED_NORMAL")
    return o


base = part("base", (0.037, 0.061, 0.093))
lid = part("lid", (0.81, 0.732, 0.56))
if not universal:
    cap = part("mode", (0.98, 0.113, 0.019))
b.ops.object.camera_add()
cam = b.context.object
scene.camera = cam
scene.render.image_settings.file_format = "JPEG"
scene.render.image_settings.quality = 94
cam.data.type = "ORTHO"


def shoot(name, offset, target, scale):
    cam.location = Vector(target) + Vector(offset)
    point(cam, target)
    cam.data.ortho_scale = scale
    scene.render.filepath = str(out / (name + ".jpg"))
    b.ops.render.render(write_still=True)


shoot("hero", (46, -80, 91), (16, -19.5, 3), 88)
shoot("ports", (95, -36, 49), (16, -19.5, 3), 86)
lid.location.z += 36
if not universal:
    cap.location.z += 15
base.location.z -= 15
plane.location.z -= 15
if universal and ch32:
    light((0, -62, -60), 45, 57000)
    plane.location.z = 60
    base.location.z -= 12
    shoot("exploded", (55, -100, -47), (16, -19.5, 8), 128)
else:
    shoot("exploded", (59, -92, 49), (16, -19.5, 15), 114)
