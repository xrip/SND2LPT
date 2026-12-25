"""Build one board bundle for both populations and one portable viewer."""

import base64
import csv
import gzip
import json
import re
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
BUILD = ROOT / "build"


def read(name):
    return (DOCS / name).read_text(encoding="utf-8")


def encode(data):
    return base64.b64encode(data).decode("ascii")


def board_model():
    path = BUILD / "SND2LPT.glb"
    if path.exists():
        return path.read_bytes()
    # A checkout includes the compressed board. KiCad exports replace it on rebuild.
    payload = json.loads(read("board.js").split("window.offlineModels = ")[1].strip().rstrip(";"))
    return gzip.decompress(base64.b64decode(payload["board.glb"]))


def link_bom(omitted):
    path = DOCS / "ibom.html"
    html = read("ibom.html")
    if "IBOM_EVENT_TYPES" not in html or "var storagePrefix" not in html:
        raise ValueError("Unsupported InteractiveHtmlBom export")
    # Filter the assembly list only. The pad and footprint indices belong to the physical board.
    code = """// SND2LPT population
const populations = OMITTED;
const allParts = {...pcbdata.bom};
function setPopulation(chip) {
  const omitted = populations[chip];
  pcbdata.metadata.title = 'SND2LPT ' + chip.toUpperCase();
  for (const layer of ['F','B','both']) {
    pcbdata.bom[layer] = allParts[layer].map(group => group.filter(([ref]) => !omitted.includes(ref)))
                                      .filter(group => group.length);
  }
  pcbdata.bom.skipped = [...allParts.skipped];
  pcbdata.footprints.forEach(({ref}, index) => {
    if (omitted.includes(ref)) pcbdata.bom.skipped.push(index);
  });
  if (typeof initDone !== 'undefined' && initDone) {
    clearHighlightedFootprints();
    populateMetadata();
    populateBomBody();
    redrawIfInitDone();
  }
}
function selectedChip() { return location.hash === '#ch32' ? 'ch32' : 'py32'; }
setPopulation(selectedChip());
window.addEventListener('hashchange', () => setPopulation(selectedChip()));
window.addEventListener('message', event => {
  if (event.source === parent && ['py32','ch32'].includes(event.data?.snd2lptChip)) {
    setPopulation(event.data.snd2lptChip);
  }
});
window.addEventListener('load', () => {
  if (parent !== window) return;
  const picker = document.createElement('select');
  picker.setAttribute('aria-label','MCU');
  for (const chip of Object.keys(populations)) picker.add(new Option(chip.toUpperCase(),chip));
  picker.value = selectedChip();
  picker.onchange = () => location.hash = picker.value;
  document.getElementById('board-info').prepend(picker);
});
// End population
"""
    html = re.sub(r"// SND2LPT population.*?// End population\n", "", html, flags=re.DOTALL)
    html = html.replace(
        "var storagePrefix", code.replace("OMITTED", json.dumps(omitted)) + "var storagePrefix", 1
    )
    if "snd2lpt-bom" not in html:
        html = html.replace(
            "</body>",
            """<script>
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
</script>
</body>""",
        )
    path.write_text("\n".join(line.rstrip() for line in html.splitlines()) + "\n", encoding="utf-8")


def main():
    BUILD.mkdir(exist_ok=True)
    model = board_model()
    size = struct.unpack_from("<I", model, 12)[0]
    nodes = json.loads(model[20 : 20 + size])["nodes"]
    refs = {n["name"] for n in nodes if n.get("children") and n.get("name")}
    rows = list(csv.DictReader(read("bom.csv").splitlines()))
    if refs != {row["Reference"] for row in rows}:
        raise ValueError("Export all components, including DNP parts, to build/SND2LPT.glb")
    omitted = {
        chip.lower(): [r["Reference"] for r in rows if r[chip] == "0"] for chip in ("PY32", "CH32")
    }
    link_bom(omitted)
    files = {"board.glb": model}
    for name in ("placement.json", "lid.stl", "base.stl"):
        path = "../case/" + name
        files[path] = (DOCS / path).read_bytes()
    bundle = {k: encode(gzip.compress(v, mtime=0)) for k, v in files.items()}
    script = (
        "window.omitted = "
        + json.dumps(omitted)
        + ";\nwindow.offlineModels = "
        + json.dumps(bundle, indent=2)
        + ";\n"
    )
    (DOCS / "board.js").write_text(script, encoding="ascii")

    html = re.sub(r"\?v=[0-9a-f]+", "", read("viewer.html"))
    html = html.replace(
        '<link rel="stylesheet" href="assembly.css">', "<style>" + read("assembly.css") + "</style>"
    )
    for name in ("three.min.js", "assembly.js"):
        html = html.replace(f'<script defer src="{name}"></script>', "")
    html = html.replace('href="../"', 'href="https://github.com/xrip/SND2LPT#readme"')
    scripts = [
        "/*" + read("three.LICENSE.txt") + "*/",
        read("three.min.js"),
        script,
        "window.packedAssets = {};",
        "function unpack(data,type) { return URL.createObjectURL(new Blob([Uint8Array.from(atob(data), c => c.charCodeAt(0))], {type})); }",
    ]
    assets = {
        "../case/print.3mf": "model/3mf",
        "pinout.svg": "image/svg+xml",
        "schematic.svg": "image/svg+xml",
        "ibom.html": "text/html",
    }
    for view in ("hero", "front", "back", "ports"):
        assets[f"renders/{view}.jpg"] = "image/jpeg"
    for side in ("top", "bottom"):
        assets[f"renders/{side}.png"] = "image/png"
    for name, mime in assets.items():
        data = encode((DOCS / name).read_bytes())
        scripts.append(f'window.packedAssets["{name}"] = unpack("{data}","{mime}");')
    scripts.append(read("assembly.js"))
    html = html.replace("</body>", "<script>" + "\n".join(scripts) + "</script></body>")
    (BUILD / "SND2LPT-viewer.html").write_text(html, encoding="utf-8")


if __name__ == "__main__":
    main()
