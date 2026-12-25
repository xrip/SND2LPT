# SND2LPT PCB

[KiCad project](SND2LPT.kicad_pro) · [Schematic](SND2LPT.kicad_sch) · [PCB](SND2LPT.kicad_pcb) · [Circuit PDF](../docs/universal/universal.pdf) · [Pin map](../docs/universal/pinout.svg) · [Case](../case/print.3mf)

Both variants use the same 41.5 × 39.0 mm board. Use two copper layers and 1.6 mm FR-4. Keep the project libraries next to the KiCad files.

**Install one MCU only.** U1 and U2 share the data bus, control signals, supply, reset, boot contact and PWM outputs. If you fit both chips, their outputs can drive the same wire to opposite levels.

## Select the assembly

| KiCad variant | PY32 | CH32 |
| --- | --- | --- |
| Fit | U1, PY32F003F18P6TU on front | U2, CH32V003F4P6 on back |
| Leave empty | U2 | U1, R3, R4 |
| Status | Fit R3 and R4, 330 Ω each, for automatic detection | ACK only. Select Stereo and FTL manually. |
| Front | [![PY32 front](../docs/universal/py32/top.png)](../docs/universal/py32/top.png) | [![CH32 front](../docs/universal/ch32/top.png)](../docs/universal/ch32/top.png) |
| Back | [![PY32 back](../docs/universal/py32/bottom.png)](../docs/universal/py32/bottom.png) | [![CH32 back](../docs/universal/ch32/bottom.png)](../docs/universal/ch32/bottom.png) |
| Parts | [CSV](../docs/universal/py32/bom.csv) · [Interactive BOM](../docs/universal/py32/ibom.html) | [CSV](../docs/universal/ch32/bom.csv) · [Interactive BOM](../docs/universal/ch32/ibom.html) |
| Software | [PY32 firmware](../README.md#install-py32-firmware) | [CH32 firmware editions](../ch32/README.md) |

Select PY32 or CH32 in KiCad 10 before you export the bill of materials (BOM). Use the same variant for the placement file and assembly model. Exclude parts marked DNP (do not populate). The default population matches PY32. Both variants use the same copper and drill files.

## Assemble the board

1. Check the chip marking against the table. Locate the correct footprint on the board.
2. Align the dot on the chip with the pin 1 triangle. Solder the MCU to that footprint.
3. Fit C7 (47 µF) beside J2. Align its positive lead with the plus mark. See the [USB supply check](#usb-supply-check).
4. Fit a 100 nF capacitor at C1 for MCU supply decoupling. Fit another at C2 for reset.
5. Fit 1 kΩ resistors at R1 and R2. For automatic detection on PY32, fit 330 Ω resistors at R3 and R4.
6. Fit 10 nF capacitors at C3 and C4. Fit 10 µF capacitors at C5 and C6. Align the positive leads with the plus marks.
7. Fit J1 across the PCB edge. Pins 1–13 go on the front. Pins 14–25 go on the back.
8. Fit one USB power connector at J2. Fit the stereo jack at J3.
9. Fit a 2.54 mm header at J4 or use temporary contacts. Check for shorts between +5 V and ground before you apply power.

### Capacitor dimensions

C5, C6 and C7 use the same hybrid footprint. For through-hole assembly, use radial capacitors with a body diameter of 5 mm or less. The two 0.8 mm holes have a center spacing of **5.08 mm**. For capacitors with 2.50 mm lead spacing, form the leads before soldering. Support the leads during bending to protect the seal.

The [STEP model](SND2LPT.3dshapes/CP_Radial_D5.0mm_P5.08mm.step) shows a 6.5 mm body with 2 mm below it for the bends. The total height above the PCB is 8.5 mm. The lid allows 9.35 mm nominally. Check the assembled height and tolerances of the actual part. The model represents a generic capacitor. To regenerate it, run `python pcb/capacitor.py` with CadQuery 2.8.0.

### USB supply check

C7 connects directly across +5 V and ground at J2. C1 provides local decoupling at the MCU. J4 is a service connector.

A 47 µF capacitor can cause a current surge when you connect USB power. The [USB 2.0 specification, section 7.2.4.1](https://www.seriesten.org/docs/protocols/USB_2.0_Specification.pdf#page=205) uses a 10 µF reference load for this check. Measure the current and supply voltage at connection with the intended host and cable. Check for a supply interruption or a reset. The layout checks do not establish USB compliance.

## Programming and recovery

The square pad marks J4 pin 1. **Disconnect the DB25 before you connect a programmer.** Supply the board through J2. Leave the programmer power lead disconnected. Never supply power through BOOT or a signal pin.

| J4 | Mark | PY32 | CH32 |
| --- | --- | --- | --- |
| 1 | TX | PA2 to adapter RX | LPT D2. Leave open. |
| 2 | RX | PA3 from adapter TX | LPT D3. Leave open. |
| 3 | 5V | Board +5 V for the BOOT link | Board +5 V. Leave open. |
| 4 | G | Ground | Ground |
| 5 | SWIO | Leave open | PD1 to WCH-LinkE |
| 6 | BOOT | PF4, active high | PA2, active low in the VOXF loader |

### PY32 UART programming

1. Connect a UART adapter with compatible signal levels. Use the TX, RX and ground connections in the table.
2. Connect J4 pin 6 to pin 3 before you apply power.
3. Apply power to reset the MCU. The universal header has no NRST pin.
4. Disconnect the link after reset. Follow the [UART flashing instructions](../README.md#install-py32-firmware).

### CH32 programming

Use SWIO for initial programming and recovery. The VOXF bootloader checks PA2 only when it runs. Connect J4 pin 6 to pin 4 to request recovery when the loader starts. This link alone cannot start the bootloader. Use SWIO if the application cannot start it.

### Normal operation

Disconnect the programmer before you connect the LPT host. Leave pin 6 open. Use the DOS utility to select the mode. Use [SND2LPT FLASH](../README.md#update-firmware-from-dos) for LPT updates with compatible firmware.

### Manual entry for PY32 diagnostics

If a wiring fault blocks the echo command, use this procedure with the LPT host connected.

1. Start the board with J4 pin 6 open. Wait until startup ends.
2. Connect J4 pin 6 to pin 3 for two seconds.
3. Disconnect the link.
4. Run `SND2LPT DIAG` within ten seconds.

## Layout and checks

U1 uses 45° on F.Cu. U2 uses 135° on B.Cu in KiCad coordinates. Both footprints feed the same two filters. The left PWM connection uses one via. The right channel uses the plated R2 pad. The filtered and AC-coupled signals use no signal vias.

The supply enters through J2 at the upper right. The LPT data bus stays outside the filtered audio section. Both channels run on F.Cu over the B.Cu ground plane. The channels do not cross. Ground vias connect the pours around the audio section.

- Left channel. R1 feeds C5 and the tip of J3. C3 connects the filter node to ground.
- Right channel. R2 feeds C6 and the ring of J3. C4 connects the filter node to ground.

We measured the minimum planar gaps between copper edges on both layers. The check included pad shapes, tracks and vias after the filter resistors.

| From filtered audio to | Approximate minimum gap |
| --- | ---: |
| Digital signals | 2.41 mm |
| +5 V | 4.84 mm |
| Other filtered channel | 4.14 mm (C3 pad 1 to R2 pad 2) |
| Opposite PWM channel | 3.20 mm |

These distances do not predict the analog noise floor.

KiCad 10.0.9 reported no ERC violations, DRC violations, unconnected pads or schematic mismatches. The two STEP assemblies clear the case. The nominal gap below U2 is 1.215 mm. J4 has 0.815 mm above the modeled pins. Check the physical parts before a production run.

The universal prototype still needs physical tests. Check power, reset, programming and the DB25 connection first. Compare both audio channels at idle and during heavy LPT traffic.

## Regenerate the files

Create the `build` directory first. Run KiCad 10 from the repository root. Use the project libraries in this directory. Do not export an unfiltered assembly with both chips installed.

```sh
kicad-cli sch erc --exit-code-violations -o build/erc.txt pcb/SND2LPT.kicad_sch
kicad-cli pcb drc --refill-zones --schematic-parity --exit-code-violations -o build/drc.txt pcb/SND2LPT.kicad_pcb
kicad-cli sch export bom --variant PY32 --exclude-dnp -o docs/universal/py32/bom.csv pcb/SND2LPT.kicad_sch
kicad-cli sch export bom --variant CH32 --exclude-dnp -o docs/universal/ch32/bom.csv pcb/SND2LPT.kicad_sch
```

Use `--variant PY32` or `--variant CH32` for the KiCad renders. For STEP and GLB, use `--no-dnp` and check the references against the corresponding CSV. Include tracks, pads, zones, silkscreen and solder mask in each GLB. Keep the default origin. Save each model as `board.glb` in the same directory as its CSV.

For InteractiveHtmlBom, select the matching KiCad variant. Exclude U2 for PY32 or U1, R3 and R4 for CH32. The viewer packer adds the script that sends row selections to the 3D viewer. Regenerate the [case renders](../case/README.md) after you change the models. Then run `python tools/pack_viewer.py`.
