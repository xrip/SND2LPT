# SND2LPT PCB for an RP2040 module

English · [Русский](README.ru.md)

[KiCad project](SND2LPT-RP2040.kicad_pro) · [Schematic](SND2LPT-RP2040.kicad_sch) · [PCB](SND2LPT-RP2040.kicad_pcb)

![RP2040 board, top side](board.png)

The board uses a ready-made **YD-RP2040** module from VCC-GND Studio. The module supplies the board from its USB-C port. The board measures 75 × 40 mm. The [case](../../case/README.md) for the PY32 and CH32 board does not fit it.

**No one has assembled this board yet.** Order a small quantity first. Check your module before you order: the two pin rows must be 17.78 mm apart, and pin 35 must be GP29.

## Parts

| Reference | Quantity | Part | Function |
| --- | ---: | --- | --- |
| U1 | 1 | YD-RP2040 on two 1×20 headers, 2.54 mm | MCU and 5 V supply |
| U2 | 1 | SN74LVC161284DL or DLR, SSOP-48, 0.635 mm | LPT interface between 5 V and 3.3 V |
| U3 | 1 | PCM5102A, TSSOP-20 | I2S DAC |
| U4 | 1 | LP5907MFX-3.3, SOT-23-5 | Separate 3.3 V supply for the DAC |
| C1, C2, C6, C7, C8, C12 | 6 | 100 nF, X7R, 0805 | Decoupling |
| C3, C4, C5, C9, C10, C11, C13 | 7 | 2.2 µF, X7R or X5R, 10 V, 0805 | Supply and DAC charge pump |
| C14, C15 | 2 | 2.2 nF, C0G, 0805 | Output filter |
| R1, R2 | 2 | 470 Ω, 0805 | Output filter |
| J1 | 1 | Male DB25 with solder cups | LPT |
| J2 | 1 | SJ1-3523N stereo jack, 3.5 mm | Line output |
| SW1 | 1 | 6 × 6 mm push button | Mode |

Check that you can buy U2 before you order the board. It has no pin-compatible replacement in a common logic family. The TSSOP-48 version (DGG) does not fit.

## Assemble the board

1. Solder U2, U3 and U4 first. Align pin 1 with the triangle. Check adjacent pins for solder bridges.
2. Solder the capacitors and resistors.
3. Install the male DB25 at J1 across the board edge. Solder pins 1–13 on the front and pins 14–25 on the back.
4. Install J2 and SW1.
5. Install U1 with its USB-C port at the board edge. Pin 1 has the square pad.
6. Check for a short from ground to U1 pins 36 (3V3) and 40 (Vout). Correct any short before you apply power.
7. Hold BOOT on the module and connect USB. Copy `RP2040.uf2` to the new drive.
8. Connect the LPT cable. Run `SND2LPT DIAG`.

Use `SND2LPT FLASH RP2040.BIN` for [later updates from DOS](../../dos/README.md#firmware-updates).

## Design

- **LPT.** U2 is an IEEE 1284 interface with 5 V tolerant pins, input hysteresis and pull-up resistors on the cable side. It does not feed current from the PC into an unpowered board.
- **Audio.** The DAC receives its own regulated supply from the module Vout pin. GP29 keeps the DAC muted until the firmware starts.
- **Layout.** The LPT tracks stay at J1 and below the module. The back side is a ground plane without tracks below the audio section.

| Copper gap | Minimum |
| --- | ---: |
| DAC outputs to digital signals | 4.25 mm |
| Filtered audio to digital signals | 6.43 mm |
| DAC outputs to the LPT signals | 8.40 mm |

These distances do not predict the analog noise floor.

KiCad 10.0.9 reported no ERC violations, DRC violations, unconnected pads or schematic mismatches. The netlist agrees with the pins in [rp2040_hal.h](../../rp2040/rp2040_hal.h). The module dimensions come from an [unofficial collection of its data](https://github.com/initdc/YD-RP2040).

## Regenerate the files

Run KiCad 10 from the repository root.

```sh
kicad-cli pcb drc --refill-zones --schematic-parity --exit-code-violations -o build/drc.txt pcb/rp2040/SND2LPT-RP2040.kicad_pcb
kicad-cli pcb export gerbers --layers F.Cu,B.Cu,F.Mask,B.Mask,F.Paste,F.SilkS,B.SilkS,Edge.Cuts -o build/rp2040-gerbers/ pcb/rp2040/SND2LPT-RP2040.kicad_pcb
kicad-cli pcb export drill -o build/rp2040-gerbers/ pcb/rp2040/SND2LPT-RP2040.kicad_pcb
```

Select two copper layers and 1.6 mm FR-4. J1 needs this thickness.
