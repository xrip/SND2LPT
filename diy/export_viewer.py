"""Batch the evaluated Blender meshes by assembly part for the offline viewer."""

import base64
import gzip
import json
from collections import defaultdict
from pathlib import Path

import bpy as b
from layout import out, parts


def export():
    objects = defaultdict(list)
    b.ops.object.select_all(action="SELECT")
    b.context.view_layer.objects.active = b.context.selected_objects[0]
    b.ops.object.convert(target="MESH")
    for o in b.context.scene.objects:
        objects[o["part"]].append(o)
    for name, group in objects.items():
        b.ops.object.select_all(action="DESELECT")
        for o in group:
            o.select_set(True)
        first = group[0]
        # Joining into a shared mesh would modify every instance of that mesh.
        first.data = first.data.copy()
        b.context.view_layer.objects.active = first
        if len(group) > 1:
            b.ops.object.join()
        first.name = name
    glb = (Path("build") / (out.name + ".glb")).resolve()
    glb.parent.mkdir(exist_ok=True)
    b.ops.export_scene.gltf(
        filepath=str(glb), export_format="GLB", export_cameras=False, export_animations=False
    )
    data = base64.b64encode(gzip.compress(glb.read_bytes(), mtime=0)).decode()
    locations = {ref: list(pins.values()) for ref, pins in parts.items()}
    (out / "model.js").write_text(
        "window.perfboard = "
        + json.dumps(locations)
        + ";\nwindow.offlineModels = "
        + json.dumps({"perfboard.glb": data})
        + ";\n",
        encoding="ascii",
    )
