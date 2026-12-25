# VOX / 01 universal PCB

[KiCad project](universal.kicad_pro) · [Schematic](universal.kicad_sch) · [PCB](universal.kicad_pcb) · [Circuit PDF](../docs/universal/universal.pdf) · [Pin map](../docs/universal/pinout.svg) · [Case](../case/universal/print.3mf)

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
| Software | [PY32 firmware](../README.md#building-and-flashing) | [CH32 firmware editions](../ch32/README.md#editions) |

Select PY32 or CH32 in KiCad 10 before you export the bill of materials (BOM). Use the same variant for the placement file and assembly model. Exclude parts marked DNP (do not populate). The default population matches PY32. Both variants use the same copper and drill files.

## Assemble the board

1. Check the chip marking against the table. Locate the correct footprint on the board.
2. Align the dot on the chip with the pin 1 triangle. Solder the MCU to that footprint.
3. Fit a 47 µF capacitor at C7 for +5 V bulk decoupling beside J2. Align the positive lead of C7 with the plus mark.
4. Fit a 100 nF capacitor at C1 for MCU supply decoupling. Fit another at C2 for reset.
5. Fit 1 kΩ resistors at R1 and R2. For automatic detection on PY32, fit 330 Ω resistors at R3 and R4.
6. Fit 10 nF capacitors at C3 and C4. Fit 10 µF capacitors at C5 and C6. Align the positive leads with the plus marks.
7. Fit J1 across the PCB edge. Pins 1–13 go on the front. Pins 14–25 go on the back.
8. Fit one USB power connector at J2. Fit the stereo jack at J3.
9. Fit a 2.54 mm header at J4 or use temporary contacts. Check for shorts between +5 V and ground before you apply power.

## Programming and recovery

The square pad marks J4 pin 1. **Disconnect the DB25 before you connect a programmer.** Use one regulated supply. Never supply power through BOOT or a signal pin.

| J4 | Mark | PY32 | CH32 |
| --- | --- | --- | --- |
| 1 | TX | PA2 to adapter RX | LPT D2. Leave open. |
| 2 | RX | PA3 from adapter TX | LPT D3. Leave open. |
| 3 | 5V | +5 V | +5 V |
| 4 | G | Ground | Ground |
| 5 | SWIO | Leave open | PD1 to WCH-LinkE |
| 6 | BOOT | PF4, active high | PA2, active low in the VOXF loader |

### PY32 UART programming

1. Connect a UART adapter with compatible signal levels. Use the TX, RX and ground connections in the table.
2. Connect J4 pin 6 to pin 3 before you apply power.
3. Apply power to reset the MCU. The universal header has no NRST pin.
4. Disconnect the link after reset. Follow the [UART flashing instructions](../README.md#flashing-over-uart-isp).

### CH32 programming

Use SWIO for initial programming and recovery. The VOXF bootloader checks PA2 only when it runs. Connect J4 pin 6 to pin 4 to request recovery when the loader starts. This link alone cannot start the bootloader. Use SWIO if the application cannot start it.

### Normal operation

Disconnect the programmer before you connect the LPT host. Leave pin 6 open. Use the DOS utility to select the mode. Compatible firmware can request an LPT update with `PY32VOX FLASH`.

### Manual entry for PY32 diagnostics

If a wiring fault blocks the echo command, use this procedure with the LPT host connected.

1. Start the board with J4 pin 6 open. Wait until startup ends.
2. Connect J4 pin 6 to pin 3 for two seconds.
3. Disconnect the link.
4. Run `PY32VOX DIAG` within ten seconds.

## Layout and checks

U1 uses 45° on F.Cu. U2 uses 135° on B.Cu in KiCad coordinates. Both footprints feed the same two filters. The left PWM connection uses one via. The right channel uses the plated R2 pad. The filtered and AC-coupled signals use no signal vias.

The supply enters from J2 at the upper right with C7 (47 µF) placed beside J2 for bulk decoupling. The data bus stays outside the filtered audio section. Both filtered audio channels route on F.Cu in flow-through order (`R1 -> C3 -> C5 -> J3` and `R2 -> C4 -> C6 -> J3`) over an unbroken B.Cu ground plane, with no left-right crossings and 18 ground stitching vias around the audio area.

A planar copper check included pads and both routing layers. The filtered audio nets have at least 2.31 mm edge clearance to digital signals, 3.58 mm to +5 V, and 4.66 mm between left and right filtered channels. These distances do not predict the analog noise floor.

KiCad 10.0.9 reported no ERC violations, DRC violations, unconnected pads or schematic mismatches. The two STEP assemblies clear the case. The nominal gap below U2 is 1.215 mm. J4 has 0.815 mm above the modeled pins. Check the physical parts before a production run.

The universal prototype still needs physical tests. Check power, reset, programming and the DB25 connection first. Compare both audio channels at idle and during heavy LPT traffic.

## Regenerate the files

Use KiCad 10 from the repository root. Use the project libraries in this directory. Do not export an unfiltered assembly with both chips installed.

```sh
kicad-cli sch erc --exit-code-violations -o build/erc.txt pcb/universal.kicad_sch
kicad-cli pcb drc --refill-zones --schematic-parity --exit-code-violations -o build/drc.txt pcb/universal.kicad_pcb
kicad-cli sch export bom --variant PY32 --exclude-dnp -o docs/universal/py32/bom.csv pcb/universal.kicad_sch
kicad-cli sch export bom --variant CH32 --exclude-dnp -o docs/universal/ch32/bom.csv pcb/universal.kicad_sch
```

Use `--variant PY32` or `--variant CH32` for the KiCad renders. For STEP and GLB, use `--no-dnp` and check the references against the corresponding CSV. Include tracks, pads, zones, silkscreen and solder mask in each GLB. Keep the default origin. Save each model as `board.glb` in the same directory as its CSV.

For InteractiveHtmlBom, select the matching KiCad variant. Exclude U2 for PY32 or U1, R3 and R4 for CH32. Retain the final script that sends row selections to the 3D viewer. Regenerate the [case renders](../case/README.md) after you change the models. Then run `python tools/pack_viewer.py`.
