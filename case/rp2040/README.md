# SND2LPT RP2040 case

English · [Русский](README.ru.md)

One tray and one lid fit the 65 × 42 × 1.6 mm [RP2040 PCB](../../pcb/rp2040/README.md) with either audio output variant installed. The lid has openings for the DB25 connector, the YD-RP2040 USB-C port, the PWM 3.5 mm jack (`J2` on the right edge), and the `GY-PCM5102` 3.5 mm jack (bottom edge).

![RP2040 case views](preview.png)

The plastic body measures 66.8 × 49.5 × 19.6 mm. It assumes both `YD-RP2040` and `GY-PCM5102` are soldered on standard 2.54 mm male pin headers, not female sockets.

**No one has printed this case yet.** Check the printed parts against your actual modules and plugs before you apply power.

## Print and assemble

1. Open [print.3mf](print.3mf) in your slicer. For separate prints, use [base.stl](base.stl) and [lid.stl](lid.stl).
2. Keep the supplied orientations and 100% scale. Use 0.2 mm layers and a 0.4 mm nozzle.
3. Print both parts without supports. The sloped clip windows and recessed top text print face-down without bridging.
4. Disconnect all cables from the board. Trim any long solder leads on the bottom of the PCB so they clear the tray floor.
5. Put the lid face down. Put the PCB in the lid with the DB25, USB-C port, and audio jack aligned with the lid openings.
6. Press the tray into the lid until all four snap-fit clips engage.
7. Check that the DB25, USB-C plug, and 3.5 mm audio plug fit cleanly before you apply power.

### Open the case

1. Disconnect all cables.
2. Insert a plastic pick into the seam pry notch between the top clips, or press the two clips through the windows on one side.
3. Lift that edge slightly. Release the other two clips and remove the tray.

## Interference checks

The generator checks the tray and lid against the KiCad STEP export of the PCB, `DB25`, `YD-RP2040` (with USB-C and pins), `J2`, `R1`, `R2`, `C1`, and `C2`. It also checks clearance envelopes for:

- `C3` and `C4` radial 10 µF capacitors (5.2 mm diameter, 8.6 mm height above the PCB).
- `GY-PCM5102` module on a 2.54 mm header (PCB, 1×6 header, and onboard 3.5 mm jack).
- USB-C, PWM 3.5 mm, and I2S 3.5 mm plug grips.

## Regenerate the case

Run these commands from the repository root with KiCad 10 and [uv](https://docs.astral.sh/uv/).

```sh
kicad-cli pcb export step --force -o build/RP2040.step pcb/rp2040/SND2LPT-RP2040.kicad_pcb
uv run --python 3.12 --with cadquery==2.8.0 --with trimesh --with lxml --with networkx python case/rp2040/generate.py build/RP2040.step
```

The generator writes [base.stl](base.stl), [lid.stl](lid.stl), [print.3mf](print.3mf), [SND2LPT-RP2040.step](SND2LPT-RP2040.step), and [placement.json](placement.json). Each STL is checked as a single closed volume.
