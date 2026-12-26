# SND2LPT PCB for an RP2040 module

English · [Русский](README.ru.md)

[KiCad project](SND2LPT-RP2040.kicad_pro) · [Schematic](SND2LPT-RP2040.kicad_sch) · [PCB](SND2LPT-RP2040.kicad_pcb)

![RP2040 board, top side](board.png)

The board uses a ready-made **YD-RP2040** module from VCC-GND Studio. The module supplies the board from its USB-C port. The board measures 65 × 42 mm and uses no fine-pitch SMD parts. Use the dedicated [RP2040 case](../../case/rp2040/README.md) (the PY32/CH32 case does not fit).

One board supports **two mutually exclusive audio output variants**:

- **Variant 1 — I2S DAC:** solder the ready-made **GY-PCM5102** (`PCM5102A`) module at `U2` and flash `RP2040.uf2` (`rp2040` preset). Leave `R1`, `R2`, `C1`–`C4`, and `J2` unpopulated.
- **Variant 2 — Stereo PWM:** solder the RC filter (`R1`, `R2`, `C1`–`C4`) and 3.5 mm jack `J2`, then flash `RP2040_PWM.uf2` (`rp2040-pwm` preset). Leave `U2` unpopulated.

**Do not solder both variants on the same board.** Both share `GP26` and `GP27`, and the `GY-PCM5102` module covers the PWM filter area.

**No one has assembled this board yet.** Order a small quantity first. Check your module before you order: the two pin rows must be 17.78 mm apart.

## Parts

### Common parts

| Reference | Quantity | Part | Function |
| --- | ---: | --- | --- |
| U1 | 1 | YD-RP2040 on two 1×20 headers, 2.54 mm | MCU and 5 V supply |
| J1 | 1 | Male DB25 with solder cups | LPT |

### Variant 1: I2S DAC (leave PWM parts unpopulated)

| Reference | Quantity | Part | Function |
| --- | ---: | --- | --- |
| U2 | 1 | GY-PCM5102 (`PCM5102A`) module on 1×6 header, 2.54 mm | I2S stereo DAC and 3.5 mm jack |

### Variant 2: Stereo PWM (leave U2 unpopulated)

The resistors and capacitors use hybrid THT / SMD (1206 or 0805) footprints. Install either through-hole or SMD parts.

| Reference | Quantity | Part | Function |
| --- | ---: | --- | --- |
| R1, R2 | 2 | 1 kΩ, 1/4 W axial or 1206/0805 | PWM RC filter |
| C1, C2 | 2 | 10 nF, radial 5.08 mm or 1206/0805 | PWM RC filter |
| C3, C4 | 2 | 10 µF, radial 5.08 mm or 1206/0805 | DC blocking (`+` toward `R1`/`R2`) |
| J2 | 1 | SJ1-3523N stereo jack, 3.5 mm | Line output |

## Assemble the board

1. Install the male DB25 at `J1` across the board edge. Solder pins 1–13 on the front and pins 14–25 on the back.
2. Install **one** audio output variant:
   - **I2S variant:** solder the `GY-PCM5102` module onto the 1×6 header at `U2`. Match `SCK`, `BCK`, `DIN`, `LCK`, `GND`, and `VIN` to the silkscreen labels. Leave `R1`, `R2`, `C1`–`C4`, and `J2` empty.
   - **PWM variant:** solder `R1`, `R2`, `C1`–`C4` (observe polarity on `C3` and `C4`: `+` is left), and `J2`. Leave `U2` empty.
3. Install `U1` with its USB-C port at the board edge. Pin 1 has the square pad.
4. Check for a short from ground to `U1` pin 40 (`VOUT`). Correct any short before you apply power.
5. Hold `BOOT` on the module and connect USB. Copy `RP2040.uf2` (I2S variant) or `RP2040_PWM.uf2` (PWM variant) to the new drive.
6. Connect the LPT cable. Run `SND2LPT DIAG`.

Use `SND2LPT FLASH RP2040.BIN` or `SND2LPT FLASH RP2040_PWM.BIN` for [later updates from DOS](../../dos/README.md#firmware-updates).

## Design

- **LPT.** DB25 pins connect directly to RP2040 digital pins `GP1`–`GP17` without a level shifter. `GP0`, `GP18`, `GP29`, and `3V3` are left unconnected on the PCB. Although not officially rated for 5 V, these digital RP2040 pins handle 5 V LPT signals in this design. Check your host port levels if you use an uncommon adapter.
- **Shared audio pins.** Both output variants use `GP26` and `GP27`:
  - `GP26`: `I2S_DATA` (I2S) / `PWM_L` (`PWM5_A`, 96 kHz PWM)
  - `GP27`: `I2S_BCLK` (I2S) / `PWM_R` (`PWM5_B`, 96 kHz PWM)
  - `GP28`: `I2S_LRCLK` (I2S only)
- **I2S module.** `U2` uses the `GY-PCM5102` purple breakout board (~32 × 17 mm). Its `SCK` pin connects to `GND` on the PCB so the `PCM5102A` uses its internal PLL. `VIN` connects to `U1` pin 40 (`VOUT`).
- **PWM filter.** Each channel uses a 1 kΩ / 10 nF low-pass filter (~15.9 kHz cutoff) followed by a 10 µF DC-blocking capacitor into `J2`. The firmware drives 96 kHz stereo PWM on slice 5 (`GP26`/`GP27`) from a 153.6 MHz clock (1,600 levels).

KiCad 10.0.9 reported 0 ERC errors, 0 ERC warnings, 0 DRC violations, 0 unconnected pads, and 0 schematic mismatches. The netlist agrees with the pins in [rp2040_hal.h](../../rp2040/rp2040_hal.h). The module dimensions come from an [unofficial collection of its data](https://github.com/initdc/YD-RP2040).

## Regenerate the files

Run KiCad 10 from the repository root.

```sh
kicad-cli pcb drc --refill-zones --schematic-parity --exit-code-violations -o build/drc.txt pcb/rp2040/SND2LPT-RP2040.kicad_pcb
kicad-cli pcb export gerbers --layers F.Cu,B.Cu,F.Mask,B.Mask,F.Paste,F.SilkS,B.SilkS,Edge.Cuts -o build/rp2040-gerbers/ pcb/rp2040/SND2LPT-RP2040.kicad_pcb
kicad-cli pcb export drill -o build/rp2040-gerbers/ pcb/rp2040/SND2LPT-RP2040.kicad_pcb
```

Select two copper layers and 1.6 mm FR-4. `J1` needs this thickness.
