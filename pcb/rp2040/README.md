# SND2LPT PCB for an RP2040 module

English · [Русский](README.ru.md)

[KiCad project](SND2LPT-RP2040.kicad_pro) · [Schematic](SND2LPT-RP2040.kicad_sch) · [PCB](SND2LPT-RP2040.kicad_pcb) · [DIY wiring without a PCB](../README.md#rp2040)

![RP2040 board, top side](board.png)

The board uses a ready-made **YD-RP2040** module from VCC-GND Studio. The module supplies the board from its USB-C port. The board measures 65 × 42 mm and uses no fine-pitch SMD parts. Use the dedicated [RP2040 case](../../case/rp2040/README.md) (the PY32/CH32 case does not fit).

**Install only one audio output.** The two circuits share `GP26` and `GP27`.
The `GY-PCM5102` module covers the PWM filter area.

| Output | Install | Leave empty | Standard image and preset |
| --- | --- | --- | --- |
| I2S DAC | `GY-PCM5102` (`PCM5102A`) at `U2` | `R1`, `R2`, `C1`–`C4`, `J2` | `RP2040.uf2` · `rp2040` |
| Stereo PWM | RC filter and 3.5 mm jack `J2` | `U2` | `RP2040PW.uf2` · `rp2040-pwm` |

Select a module with at least **4 MiB of flash** for the standard GM.DLS firmware. The dedicated Roland build needs at least **2 MiB**.

**The PCB still needs its first physical assembly test.**
Before you order, check that the two pin rows on your module are 17.78 mm apart.
Order a small quantity first.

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
2. Install the parts for the selected audio output.
   - **I2S.** Align `SCK`, `BCK`, `DIN`, `LCK`, `GND` and `VIN` with the labels. Solder the module to the 1×6 header at `U2`.
   - **PWM.** Put the positive leads of `C3` and `C4` on the left. Solder `R1`, `R2`, `C1`–`C4` and `J2`.
3. Install `U1` with its USB-C port at the board edge. Pin 1 has the square pad.
4. Check for a short from ground to `U1` pin 40 (`VOUT`). Remove any short before you apply power.
5. Hold `BOOT` while you connect the module to USB. Release `BOOT` when the drive appears.
6. Copy the [UF2 for your firmware and output](../../README.md#install-rp2040-firmware) to the drive.
7. Check the LPT signal levels before you connect the cable. See [Design](#design).
8. Connect the LPT cable. Run `SND2LPT DIAG`.

To change banks, send a full UF2 over LPT from [DOS](../../dos/README.md#firmware-updates) or [Windows 95/98](../../win/README.md#update-firmware). For GM.DLS in DOS, run `SND2LPT FLASH RP2040.UF2` or `SND2LPT FLASH RP2040PW.UF2`. A BIN update preserves the installed bank.

The [dedicated Roland firmware](../../rp2040/roland/README.md) uses the same pins. Install `RP32LA.uf2` for I2S or `RP32LAPW.uf2` for PWM.

## Design

- **LPT.** The PCB connects the DB25 directly to `GP1`–`GP17`. It has no level shifter.
  The PCB leaves `GP0`, `GP18`, `GP29` and `3V3` open.

  Projects with this wiring use 5 V LPT signals on the digital inputs.
  A [Raspberry Pi engineer](https://forums.raspberrypi.com/viewtopic.php?p=2091712) describes a 5.0 V limit for non-ADC inputs while IOVDD is at 3.3 V.
  This exceeds the [published input rating](https://datasheets.raspberrypi.com/rp2040/rp2040-datasheet.pdf#page=591).
  Do not apply 5 V before the 3.3 V supply is stable. This guidance excludes the ADC pins.

- **Audio.** Both outputs use `GP26` and `GP27`. The multi-device images use 96 kHz PWM.
  - `GP26`: `I2S_DATA` (I2S) / `PWM_L` (`PWM5_A`)
  - `GP27`: `I2S_BCLK` (I2S) / `PWM_R` (`PWM5_B`)
  - `GP28`: `I2S_LRCLK` (I2S only)
- **I2S module.** `U2` uses the `GY-PCM5102` purple breakout board (~32 × 17 mm). Its `SCK` pin connects to `GND` on the PCB so the `PCM5102A` uses its internal PLL. `VIN` connects to `U1` pin 40 (`VOUT`).
- **PWM filter.** Each channel uses a 1 kΩ / 10 nF low-pass filter (~15.9 kHz cutoff) followed by a 10 µF DC-blocking capacitor into `J2`. The multi-device firmware drives 96 kHz stereo PWM on slice 5 (`GP26`/`GP27`) from a 153.6 MHz clock (1,600 levels).

KiCad 10.0.9 reported 0 ERC errors, 0 ERC warnings, 0 DRC violations, 0 unconnected pads, and 0 schematic mismatches. The netlist agrees with the pins in [rp2040_hal.h](../../rp2040/rp2040_hal.h). The module dimensions come from an [unofficial collection of its data](https://github.com/initdc/YD-RP2040).

## Regenerate the files

Run KiCad 10 from the repository root.

```sh
kicad-cli pcb drc --refill-zones --schematic-parity --exit-code-violations -o build/drc.txt pcb/rp2040/SND2LPT-RP2040.kicad_pcb
kicad-cli pcb export gerbers --layers F.Cu,B.Cu,F.Mask,B.Mask,F.Paste,F.SilkS,B.SilkS,Edge.Cuts -o build/rp2040-gerbers/ pcb/rp2040/SND2LPT-RP2040.kicad_pcb
kicad-cli pcb export drill -o build/rp2040-gerbers/ pcb/rp2040/SND2LPT-RP2040.kicad_pcb
```

Select two copper layers and 1.6 mm FR-4. `J1` needs this thickness.
