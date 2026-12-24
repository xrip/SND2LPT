"""Bundle the local model data and the single-file py32vox viewer."""

import base64
import gzip
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"


def encode(data):
    return base64.b64encode(data).decode("ascii")


def read(name):
    return (DOCS / name).read_text(encoding="utf-8")


def main():
    files = ["py32vox.glb", "../case/placement.json"]
    files.extend(f"../case/{part}.stl" for part in ("lid", "mode", "base"))
    models = {
        name: encode(gzip.compress((DOCS / name).read_bytes(), mtime=0))
        for name in files
    }
    bundle = "window.offlineModels = " + json.dumps(models, indent=2) + ";\n"
    (DOCS / "offline.js").write_text(bundle, encoding="ascii")

    # Embedded assets have no HTTP cache keys.
    html = re.sub(r"\?v=[0-9a-f]+", "", read("viewer.html"))
    html = html.replace(
        '<link rel="stylesheet" href="assembly.css">',
        "<style>" + read("assembly.css") + "</style>",
    )
    scripts = [
        "/*" + read("three.LICENSE.txt") + "*/",
        read("three.min.js"),
        bundle,
        read("assembly.js"),
    ]
    html = html.replace('<script defer src="three.min.js"></script>', "")
    html = html.replace('<script defer src="assembly.js"></script>', "")
    html = html.replace("</body>", "<script>" + "\n".join(scripts) + "</script></body>")
    html = html.replace('href="../"', 'href="https://github.com/xrip/py32vox#readme"')
    html = html.replace('href="../diy/viewer.html"', 'href="https://xrip.github.io/py32vox/diy/viewer.html"')
    html = html.replace(" download>", ' download="py32vox.3mf">')
    for name, mime in [
        ("py32vox_3d_top.png", "image/png"),
        ("py32vox_3d_bottom.png", "image/png"),
        ("../case/hero.jpg", "image/jpeg"),
        ("../case/exploded.jpg", "image/jpeg"),
        ("../case/print.3mf", "model/3mf"),
    ]:
        data = encode((DOCS / name).read_bytes())
        html = html.replace(name, f"data:{mime};base64,{data}")
    for name, mime in [("ibom.html", "text/html"), ("py32vox.svg", "image/svg+xml")]:
        data = encode((DOCS / name).read_bytes())
        key = "bomURL" if name == "ibom.html" else "schematicURL"
        url = f'const {key} = URL.createObjectURL(new Blob([Uint8Array.from(atob("{data}"), c => c.charCodeAt(0))], {{type:"{mime};charset=utf-8"}}));'
        html = html.replace("<body>", "<body>\n<script>" + url + "</script>")
    html = html.replace("ibomFrame.src = 'ibom.html';", "ibomFrame.src = bomURL;")
    html = html.replace('href="ibom.html"', 'id="bomLink"')
    html = html.replace('href="py32vox.svg"', 'id="schematicLink"')
    html = html.replace('src="py32vox.svg"', 'id="drawing"')
    html = html.replace(
        "</body>",
        """<script>
document.getElementById('bomLink').href = bomURL;
document.getElementById('schematicLink').href = schematicURL;
document.getElementById('drawing').src = schematicURL;
</script></body>""",
    )
    out = ROOT / "build" / "py32vox-viewer.html"
    out.parent.mkdir(exist_ok=True)
    out.write_text(html, encoding="utf-8")


if __name__ == "__main__":
    main()
