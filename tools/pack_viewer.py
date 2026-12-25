"""Bundle both MCU variants for local and single-file viewing."""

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


def link_bom(prefix):
    # InteractiveHtmlBom replaces the HTML file on export.
    path = DOCS / prefix / "ibom.html"
    html = path.read_text(encoding="utf-8")
    if "snd2lpt-bom" not in html:
        if "IBOM_EVENT_TYPES" not in html or "</body>" not in html:
            raise ValueError(f"Unsupported interactive BOM: {path}")
        bridge = """<script>
if (parent !== window) {
  let row;
  function shareRefs(click) {
    if (row?.refs) parent.postMessage({type: 'snd2lpt-bom', refs: row.refs.map(r => r[0]), click}, '*');
  }
  EventHandler.registerCallback(IBOM_EVENT_TYPES.HIGHLIGHT_EVENT, ({args}) => {
    row = args;
    shareRefs(false);
  });
  document.addEventListener('click', e => {
    if (row && e.target.closest('tr')?.id === row.rowid) shareRefs(true);
  });
}
</script>"""
        html = html.replace("</body>", bridge + "\n</body>")
        path.write_text("\n".join(line.rstrip() for line in html.splitlines()) + "\n", encoding="utf-8")


def main():
    case = {
        f"../case/{name}": encode(f"../case/{name}", compress=True)
        for name in ("placement.json", "lid.stl", "base.stl")
    }
    models = {}
    assets = {
        "../case/print.3mf": "model/3mf",
        "universal/pinout.svg": "image/svg+xml",
        "universal/universal.svg": "image/svg+xml",
    }
    for chip in ("py32", "ch32"):
        prefix = f"universal/{chip}/"
        link_bom(prefix)
        glb = prefix + "board.glb"
        batch = {glb: encode(glb, compress=True), **case}
        models.update(batch)
        path = DOCS / prefix / "offline.js"
        path.write_text("window.offlineModels = " + json.dumps(batch, indent=2) + ";\n", encoding="ascii")
        assets[prefix + "ibom.html"] = "text/html"
        for side in ("top", "bottom"):
            assets[prefix + side + ".png"] = "image/png"
        for view in ("hero", "exploded", "ports"):
            assets[prefix + view + ".jpg"] = "image/jpeg"

    html = re.sub(r"\?v=[0-9a-f]+", "", read("viewer.html"))
    html = html.replace(
        '<link rel="stylesheet" href="assembly.css">', "<style>" + read("assembly.css") + "</style>"
    )
    html = html.replace('<script defer src="three.min.js"></script>', "")
    html = html.replace('<script defer src="assembly.js"></script>', "")
    html = html.replace('href="../"', 'href="https://github.com/xrip/SND2LPT#readme"')
    html = html.replace(
        'href="../diy/viewer.html"', 'href="https://xrip.github.io/SND2LPT/diy/viewer.html"'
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
    out = ROOT / "build" / "SND2LPT-viewer.html"
    out.parent.mkdir(exist_ok=True)
    out.write_text(html, encoding="utf-8")


if __name__ == "__main__":
    main()
