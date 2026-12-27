# SND2LPT case

English · [Русский](README.ru.md)

The PY32 and CH32 boards use the same tray and lid. The case fits the 41.5 × 39 × 1.6 mm PCB. The separate [RP2040 board](../pcb/rp2040/README.md) (65 × 42 mm) uses the [RP2040 case](rp2040/README.md).

| PY32 · front | CH32 · back |
| --- | --- |
| ![PY32 assembly](../docs/renders/front.jpg) | ![CH32 assembly](../docs/renders/back.jpg) |

## Print and assemble

1. Open [print.3mf](print.3mf) in your slicer. For separate prints, use [base.stl](base.stl) and [lid.stl](lid.stl).
2. Keep the supplied orientations and 100% scale. Start with 0.2 mm layers and a 0.4 mm nozzle.
3. Check the four tabs and their windows in the preview. Print both parts without supports.
4. Disconnect all cables from the board. Check the height of J4 and the capacitors. Trim leads that touch the tray.
5. Put the lid face down. Put the PCB in the lid with J2 and J3 toward the lid.
6. Align the connectors with the openings. Press the tray into the lid until all four tabs engage.
7. Check that the plugs fit before you apply power.

### Open the case

1. Disconnect all cables.
2. Use a plastic pick to press the two tabs through the windows on one side.
3. Lift that edge slightly. Release the other two tabs. Remove the tray.

The plastic body measures 43.3 × 46.5 × 17.15 mm. The DB25 flange and audio jack extend beyond the body. The [mechanical checks](../pcb/README.md#layout-and-checks) use nominal dimensions. Check the printed parts with your actual connectors.

## Regenerate the case

Use KiCad 10, Python 3.12, CadQuery 2.8.0, trimesh 5.2.6 and lxml.
Create the `build` directory in the repository root. Run these commands from that root.

```sh
kicad-cli pcb export step --force --variant PY32 --no-dnp -o build/PY32.step pcb/SND2LPT.kicad_pcb
kicad-cli pcb export step --force --variant CH32 --no-dnp -o build/CH32.step pcb/SND2LPT.kicad_pcb
python case/generate.py build/PY32.step build/CH32.step
```

The generator checks both assemblies for interference. It also checks each STL for a single closed solid. [SND2LPT.step](SND2LPT.step) contains the case in the KiCad coordinate system. The viewer uses `placement.json` to position the two STL models.

Use Python 3.11 with bpy 4.5.3 for the renders. Regenerate the [shared GLB](../pcb/README.md#regenerate-the-files) first.

```sh
python case/render.py
python case/render.py --ch32
python tools/pack_viewer.py
```

The last command updates the shared model and the interactive bill of materials (BOM). It also creates `build/SND2LPT-viewer.html`.
