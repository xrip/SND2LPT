# SND2LPT RP2040 case

English · [Русский](README.ru.md)

Both audio variants of the 65 × 42 × 1.6 mm [RP2040 PCB](../../pcb/rp2040/README.md) use the same tray and lid.
The lid has four openings.

- DB25 connector
- USB-C port on the YD-RP2040
- 3.5 mm PWM jack (`J2`) on the right edge
- 3.5 mm jack on the `GY-PCM5102` at the bottom edge

![RP2040 case views](preview.png)

The plastic body measures 66.8 × 49.5 × 19.6 mm. The design assumes standard 2.54 mm male headers for the `YD-RP2040` and `GY-PCM5102` modules. It excludes female sockets.

**The case still needs its first test print.** Check the printed parts against your actual modules and plugs before you apply power.

## Print and assemble

1. Open [print.3mf](print.3mf) in your slicer. For separate prints, use [base.stl](base.stl) and [lid.stl](lid.stl).
2. Keep the supplied orientations and 100% scale. Use 0.2 mm layers and a 0.4 mm nozzle.
3. Print both parts without supports. The sloped clip windows and recessed top text print face-down without bridging.
4. Disconnect all cables from the board. Trim long leads below the PCB so they clear the tray floor.
5. Put the lid face down. Put the PCB in the lid. Align the DB25 connector, USB-C port and audio jack with the openings.
6. Press the tray into the lid until all four snap-fit clips engage.
7. Check that the DB25, USB-C plug, and 3.5 mm audio plug fit cleanly before you apply power.

### Open the case

1. Disconnect all cables.
2. Insert a plastic pick into the notch between the top clips. Alternatively, press both clips through the windows on one side.
3. Lift that edge slightly. Release the other two clips. Remove the tray.

## Interference checks

The generator checks the tray and lid for interference with the STEP model from KiCad.
The model includes the PCB, `DB25`, `YD-RP2040` with USB-C and pins, `J2`, `R1`, `R2`, `C1` and `C2`.
The generator also checks the space for these parts.

- `C3` and `C4` radial 10 µF capacitors (5.2 mm diameter, 8.6 mm height above the PCB).
- `GY-PCM5102` module on a 2.54 mm header (PCB, 1×6 header, and onboard 3.5 mm jack).
- USB-C, PWM 3.5 mm, and I2S 3.5 mm plug grips.

## Regenerate the case

Run these commands from the repository root with KiCad 10 and [uv](https://docs.astral.sh/uv/).

```sh
kicad-cli pcb export step --force -o build/RP2040.step pcb/rp2040/SND2LPT-RP2040.kicad_pcb
uv run --python 3.12 --with cadquery==2.8.0 --with trimesh --with lxml --with networkx python case/rp2040/generate.py build/RP2040.step
```

The generator writes [base.stl](base.stl), [lid.stl](lid.stl), [print.3mf](print.3mf), [SND2LPT-RP2040.step](SND2LPT-RP2040.step), and [placement.json](placement.json). The generator checks that each STL file contains one closed volume.
