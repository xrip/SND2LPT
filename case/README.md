# SND2LPT case

Both MCU variants use the same tray and lid. The case fits the 41.5 × 39 × 1.6 mm PCB. It does not fit the 40 × 60 mm perfboard.

| PY32 · front | CH32 · back |
| --- | --- |
| ![PY32 assembly](../docs/universal/py32/exploded.jpg) | ![CH32 assembly](../docs/universal/ch32/exploded.jpg) |

## Print and assemble

1. Open [print.3mf](print.3mf) in your slicer. Keep the supplied orientations and 100% scale. For separate prints, use [base.stl](base.stl) and [lid.stl](lid.stl).
2. Start with 0.2 mm layers and a 0.4 mm nozzle. The design allows printing without supports. Check the clips and windows in the slicer preview.
3. Disconnect power and all cables. Check the height of J4 and the capacitors. Trim leads that touch the tray.
4. Place the lid face down. Insert the PCB with J2 and J3 toward the lid. Align the connectors with the openings.
5. Press the tray into the lid until all four tabs engage. Check the fit of the plugs before applying power.

To open the case, disconnect all cables. Press the two tabs on one side through the windows with a plastic pick. Lift that edge slightly. Release the other side. Open the lid to access J4.

The plastic body measures 43.3 × 46.5 × 17.15 mm. The DB25 flange and audio jack extend beyond the body. The [mechanical checks](../pcb/README.md#layout-and-checks) use nominal dimensions. Check the printed parts with your actual connectors.

## Regenerate the case

Run these commands from the repository root. Create the `build` directory first. Use KiCad 10, Python 3.12, CadQuery 2.8.0, trimesh 5.2.6 and lxml.

```sh
kicad-cli pcb export step --force --variant PY32 --no-dnp -o build/PY32.step pcb/SND2LPT.kicad_pcb
kicad-cli pcb export step --force --variant CH32 --no-dnp -o build/CH32.step pcb/SND2LPT.kicad_pcb
python case/generate.py build/PY32.step build/CH32.step
```

The generator checks both assemblies for interference. It also checks each STL for a single closed solid. [SND2LPT.step](SND2LPT.step) contains the case in the KiCad coordinate system. The viewer uses `placement.json` to position the two STL models.

Use Python 3.11 with bpy 4.5.3 for the renders. Regenerate the [GLB files](../pcb/README.md#regenerate-the-files) first.

```sh
python case/render.py
python case/render.py --ch32
python tools/pack_viewer.py
```

The last command updates the offline model bundles and creates `build/SND2LPT-viewer.html`.
