"""Bundle all four PCB assemblies for local and single-file viewing."""

import base64
import gzip
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"


def read(name):
    return (DOCS / name).read_text(encoding="utf-8")


def encode(name, *, compress=False):
    data = (DOCS / name).read_bytes()
    if compress:
        data = gzip.compress(data, mtime=0)
    return base64.b64encode(data).decode("ascii")


def main():
    models = {}
    assets = {
        "../PY32F003F18P6TU.png": "image/png",
        "ch32/pinout.svg": "image/svg+xml",
        "universal/pinout.svg": "image/svg+xml",
        "universal/universal.svg": "image/svg+xml",
    }
    for prefix, board in [
        ("", "py32vox"),
        ("ch32/", "ch32vox"),
        ("universal/py32/", "board"),
        ("universal/ch32/", "board"),
    ]:
        universal = prefix.startswith("universal/")
        case = "../case/universal/" if universal else "../case/"
        glb = prefix + board + ".glb"
        files = [glb, case + "placement.json", case + "base.stl", case + "lid.stl"]
        if not universal:
            files.append(case + "mode.stl")
            assets[prefix + board + ".svg"] = "image/svg+xml"
        batch = {path: encode(path, compress=True) for path in files}
        models.update(batch)
        path = DOCS / prefix / "offline.js"
        path.write_text("window.offlineModels = " + json.dumps(batch, indent=2) + ";\n", encoding="ascii")
        assets[case + "print.3mf"] = "model/3mf"
        assets[prefix + "ibom.html"] = "text/html"
        for side in ("top", "bottom"):
            filename = side if universal else board + "_3d_" + side
            assets[prefix + filename + ".png"] = "image/png"
        for view in ("hero", "exploded", "ports"):
            assets[(prefix or "../case/") + view + ".jpg"] = "image/jpeg"

    html = re.sub(r"\?v=[0-9a-f]+", "", read("viewer.html"))
    html = html.replace(
        '<link rel="stylesheet" href="assembly.css">', "<style>" + read("assembly.css") + "</style>"
    )
    html = html.replace('<script defer src="three.min.js"></script>', "")
    html = html.replace('<script defer src="assembly.js"></script>', "")
    html = html.replace('href="../"', 'href="https://github.com/xrip/py32vox#readme"')
    html = html.replace(
        'href="../diy/viewer.html"', 'href="https://xrip.github.io/py32vox/diy/viewer.html"'
    )
    scripts = [
        "/*" + read("three.LICENSE.txt") + "*/",
        read("three.min.js"),
        "window.offlineModels = " + json.dumps(models) + ";",
        "window.packedAssets = {};",
        "function unpack(data,type) { return URL.createObjectURL(new Blob([Uint8Array.from(atob(data), c => c.charCodeAt(0))], {type})); }",
    ]
    for name, mime in assets.items():
        scripts.append(f'window.packedAssets["{name}"] = unpack("{encode(name)}","{mime}");')
    scripts.append(read("assembly.js"))
    html = html.replace("</body>", "<script>" + "\n".join(scripts) + "</script></body>")
    out = ROOT / "build" / "py32vox-viewer.html"
    out.parent.mkdir(exist_ok=True)
    out.write_text(html, encoding="utf-8")


if __name__ == "__main__":
    main()
