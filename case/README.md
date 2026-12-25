# py32vox snap-fit case

## Universal board

Use the [two-part print plate](universal/print.3mf), or print the [tray](universal/base.stl) and [lid](universal/lid.stl) separately. The universal design omits the button, its guide and its support post. Both MCU options use the same case.

| PY32 front | CH32 back |
| --- | --- |
| ![Universal PY32](../docs/universal/py32/exploded.jpg) | ![Universal CH32](../docs/universal/ch32/exploded.jpg) |

Print each STL in its supplied orientation. Fit the board into the inverted lid. Align the connector openings. Clip the tray into place. Open the lid for access to J4. Check the header height before assembly. Trim any leads that touch the tray.

Generate the universal parts with `python case/generate.py --universal build/universal-PY32.step`. Repeat with `build/universal-CH32.step` to check the back-mounted MCU. Run `python case/render.py --universal` for PY32. Add `--ch32` for CH32. Rebuild the viewer bundles after rendering.

## Dedicated boards with MODE

![Ivory py32vox lid with waveform vents, graphite tray and orange MODE button](hero.jpg)

The case fits the 41.5 × 39 × 1.6 mm boards for [PY32F003](../README.md#pcb-kicad-10) and [CH32V003](../ch32/README.md#ch32v003-board). Both use the same STL and 3MF files. Four flexible tabs hold the lid. No screws or PCB modifications are necessary. Remove the lid for access to J4.

The plastic body measures **43.3 × 46.1 × 17.15 mm**. The MODE button adds 0.85 mm. The DB25 flange and audio jack extend beyond the body.

## Print

Open [print.3mf](print.3mf) in your slicer. It contains all three parts at 100% scale on a 94 × 63 mm footprint. Center the group on the bed. Choose the normal profile for your printer and filament. Use 0.2 mm layers for a 0.4 mm nozzle and leave supports off. The file contains geometry only.

For separate colors, print one of each STL in its supplied orientation.

| File | Orientation as supplied | Suggested material |
| --- | --- | --- |
| [base.stl](base.stl) | Flat floor down, clips up | Graphite PLA or PETG |
| [lid.stl](lid.stl) | Outside face down | Ivory PLA or PETG |
| [mode.stl](mode.stl) | Wide flange down | Orange PLA or PETG |

The waveform slots go through the lid. The sloped clip windows close without a horizontal span. The MODE stem has 0.5 mm of clearance on each side. PETG is preferable for the tray if you open the clips often.

PrusaSlicer 2.9.8 sliced all three parts without supports at nozzle/layer combinations of 0.4/0.2, 0.4/0.28 and 0.6/0.3 mm. Physical fit and clip durability still need a first print.

## Check your hardware

![USB-C and audio openings](ports.jpg)

- **USB-C** — The opening is 15 mm wide. The case clears the KiCad bare socket and a 14 × 12 mm breakout up to 8 mm high above the PCB, centered on J2. The CAD test allows a 13 × 8 mm cable grip at the bare socket. Check that your plug seats fully before closing the lid.
- **MODE** — The design assumes a 6 × 6 mm switch with the actuator 4.3 mm above the PCB surface at rest. For another height, set `SW_HEIGHT` in `generate.py` to the measured height plus the board thickness, then regenerate both the lid and the button.
- **Audio** — The lid uses the rear of the SJ1-3523N jack as a stop. Keep the space between C5 and C6 clear. The model assumes 5 mm diameter capacitors.
- **Clearance** — The ceiling is 9.35 mm above the nominal PCB top. Keep components below 9 mm. Trim soldered leads to 2 mm or less below the board. Keep the DB25 joints within 1.3 mm below the board and 1.7 mm above it.

## Assemble

| PY32F003 | CH32V003 |
| --- | --- |
| ![PY32 assembly](exploded.jpg) | ![CH32 assembly](../docs/ch32/exploded.jpg) |
| [Ports](ports.jpg) | [Ports](../docs/ch32/ports.jpg) |

1. Disconnect the board. Test the button in the lid. It must slide freely.
2. Put the lid face down. Insert the button from inside. The wide flange stays inside.
3. Lower the board into the lid, components down. Align the DB25 with the wide slot and the jack with the audio opening. Check that the stop fits behind the jack.
4. Align the tray with the board. The small internal post goes under SW1. Press evenly until all four tabs engage.
5. Turn the case over. Check that MODE clicks and returns freely. Check both plugs before connecting power.

To open the case, disconnect the cables. Press the tabs on one side gently inward through the windows with a plastic pick. Lift that edge slightly, then release the other side. Keep the button with the lid.

## Regenerate

[py32vox.step](py32vox.step) contains the three plastic parts in their assembled positions. The coordinate system matches a KiCad STEP export with the default origin. The STL files use separate print orientations.

For CH32V003, replace `pcb/py32vox.kicad_pcb` with `pcb/ch32vox.kicad_pcb`. Run these PowerShell commands from the repository root with KiCad CLI and uv on PATH.

```powershell
New-Item -ItemType Directory -Force build | Out-Null
kicad-cli pcb export step --force -o build/board.step pcb/py32vox.kicad_pcb
uv run --python 3.12 --with cadquery==2.8.0 --with trimesh==5.2.6 --with lxml==6.2.1 case/generate.py build/board.step
```

## 3D viewer

The [assembly viewer](../docs/viewer.html) uses the three STL files directly. The generator also writes `placement.json` with the offsets, rotations and colors for the assembled view. Keep it with the matching STL files. Open `docs/viewer.html` directly in a browser. After any change to the GLB, STL files or placement data, run `python tools/pack_viewer.py` from the repository root. This refreshes `docs/offline.js` and `docs/ch32/offline.js` for local viewing and creates `build/py32vox-viewer.html` for sharing as one file. The hosted page reads the original model files.

To render the case with Blender 4.5, install the `bpy` module. Run these commands from the repository root. Both renders use the transforms in `case/placement.json`.

```sh
python case/render.py
python case/render.py --ch32
python tools/pack_viewer.py
```

## Checks

The generator checks the plastic parts against each other, the USB clearance envelopes and the supplied board assembly. It checks each STL for a single closed volume. Omitting the board file skips the board fit check.

The clearances are nominal. The KiCad DB25 model uses straight pins as a substitute for solder cups. The breakout is a clearance envelope. Check the actual connector, printed clips and button travel on the first print.
