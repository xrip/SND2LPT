# SND2LPT PCB

English · [Русский](README.ru.md)

[KiCad project](SND2LPT.kicad_pro) · [Schematic](SND2LPT.kicad_sch) · [PCB](SND2LPT.kicad_pcb) · [Circuit PDF](../docs/schematic.pdf) · [Pin map](../docs/pinout.svg) · [Case](../case/print.3mf)

This board is for PY32 and CH32. The RP2040 module has a [separate board](rp2040/README.md).

## Order the PCB

1. Upload [SND2LPT-Gerbers.zip](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Gerbers.zip) to the manufacturer. Both MCUs use the same board.
2. Select two copper layers and 1.6 mm FR-4.
3. Check the preview. The outline must measure 41.5 × 39 mm. Check the four plated slots at J2 and the pads on both sides at J1.

To edit the design, extract [SND2LPT-KiCad.zip](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-KiCad.zip). Open `SND2LPT.kicad_pro` in KiCad 10. Keep the project libraries next to the KiCad files.

## Select the assembly

**Install one MCU only.** U1 and U2 share signal lines. If you install both chips, their outputs can drive the same line to opposite levels.

| KiCad variant | PY32 | CH32 |
| --- | --- | --- |
| Install | U1, PY32F003F18P6TU on front | U2, CH32V003F4P6 on back |
| Leave empty | U2 | U1, R3, R4 |
| Status | Install R3 and R4 for BUSY and PE | ACK only. Select Stereo and FTL manually. |
| MCU side | [Front](../docs/renders/top.png) | [Back](../docs/renders/bottom.png) |
| Software | [PY32 firmware](../README.md#install-py32-firmware) | [CH32 firmware editions](../README.md#install-ch32-firmware) |

The [shared BOM](../docs/bom.csv) lists the quantity for each variant. A zero means leave the footprint empty. The [interactive BOM](https://xrip.github.io/SND2LPT/docs/ibom.html) shows one variant at a time.

Select PY32 or CH32 in KiCad 10 before you export the bill of materials (BOM). Use the same variant for the placement file and assembly model. Exclude parts marked DNP (do not populate). The default variant is PY32.

## Assemble the board

Disconnect all cables before you solder. Use the [parts list](../docs/bom.csv) for your MCU.

1. Check the MCU marking and the side of the board against the table.
2. Align the pin 1 dot with the triangle. Solder the MCU. Check adjacent pins for solder bridges.
3. Install R1 and R2 (1 kΩ each).
4. For PY32 only, install R3 and R4 (330 Ω each). Without them, automatic detection and the full diagnostic test cannot work.
5. Install C1 and C2 (100 nF each). Install C3 and C4 (10 nF each).
6. Install C5 and C6 (10 µF each). Install C7 (47 µF) beside J2. Align each positive lead with the plus mark.
7. Install the male DB25 at J1 across the board edge. Solder pins 1–13 on the front and pins 14–25 on the back.
8. Install the USB-C power module at J2. Install the stereo jack at J3.
9. Install a six-pin 2.54 mm header at J4 or use temporary contacts.
10. Check for a short between +5 V and ground. Remove any short before you apply power.
11. Program the MCU. Use the [J4 pin table](#programming-and-recovery) and the instructions for your MCU.

### Capacitor dimensions

C5, C6 and C7 use the same hybrid footprint. For through-hole assembly, use radial capacitors with a body diameter of 5 mm or less. The two 0.8 mm holes have a center spacing of **5.08 mm**. For capacitors with 2.50 mm lead spacing, form the leads before you solder them. Support the leads when you bend them to protect the seal.

The [STEP model](SND2LPT.3dshapes/CP_Radial_D5.0mm_P5.08mm.step) shows a 6.5 mm body with 2 mm below it for the bends. The total height above the PCB is 8.5 mm. The lid allows 9.35 mm nominally. Check the assembled height and tolerances of the actual part. The model represents a generic capacitor. To regenerate it, run `python pcb/capacitor.py` with CadQuery 2.8.0.

### USB supply check

C7 connects directly across +5 V and ground at J2. C1 provides local decoupling at the MCU. J4 is a service connector.

A 47 µF capacitor can cause a current surge when you connect USB power. The [USB 2.0 specification, section 7.2.4.1](https://www.seriesten.org/docs/protocols/USB_2.0_Specification.pdf#page=205) uses a 10 µF reference load for this check. Measure the current and supply voltage at connection with the intended host and cable. Check for a supply interruption or a reset. The layout checks do not establish USB compliance.

## Programming and recovery

The square pad marks J4 pin 1. **Disconnect the DB25 before you connect a programmer.** Supply 5 V through J2. Leave the programmer power lead disconnected. Never supply power through BOOT or a signal pin.

| J4 | Mark | PY32 | CH32 |
| --- | --- | --- | --- |
| 1 | TX | PA2 to adapter RX | LPT D2. Leave open. |
| 2 | RX | PA3 from adapter TX | LPT D3. Leave open. |
| 3 | 5V | Board +5 V for the BOOT link | Board +5 V. Leave open. |
| 4 | G | Ground | Ground |
| 5 | SWIO | Leave open | PD1 to WCH-LinkE |
| 6 | BOOT | PF4, active high | PA2, active low in the VOXF loader |

Use [UART for PY32](../README.md#install-py32-firmware) or [SWIO for CH32](../README.md#install-ch32-firmware). J4 has no reset pin. Disconnect the programmer. Leave BOOT open for normal operation.

For [updates from DOS](../README.md#update-firmware-from-dos), connect only the LPT cable and the J2 supply.

### Manual entry for PY32 diagnostics

If a wiring fault blocks the echo command, use this procedure with the LPT host connected.

1. Start the board with J4 pin 6 open. Wait until startup ends.
2. Connect J4 pin 6 to pin 3 for two seconds.
3. Disconnect the link.
4. Run `SND2LPT DIAG` within ten seconds.

## DIY wiring

Use a male DB25 plug with solder cups. Disconnect power, the programmer and the LPT cable before you solder.

1. Look at the **solder cups**. Put the row of 13 contacts at the top. Pin 1 is at the upper right. Check the numbers on the plug.
2. Look at the **marked face of the MCU**. Put the pin 1 dot at the upper left. Check the adapter connections with a meter.
3. Match each numbered circle to the same DB25 contact. The grey rectangles show the physical MCU pins. Leave **NC** contacts open.

### PY32F003F18P6TU

Connect PA14 to DB25 pin 11 through R3. Connect PA14 to pin 12 through R4. Use a separate 330 Ω resistor for each wire. Leave pins 13 and 15 open.

![PY32 wiring from the solder cups to the MCU, power supply and stereo jack](../docs/wiring-py32.svg)

### CH32V003F4P6

Leave DB25 pins 11, 12, 13 and 15 open. Omit R3 and R4. Keep PD1 (MCU pin 18) available for SWIO.

![CH32 wiring from the solder cups to the MCU, power supply and stereo jack](../docs/wiring-ch32.svg)

### DB25 pin table

| DB25 | Signal | PY32 pin · GPIO | CH32 pin · GPIO |
| ---: | --- | --- | --- |
| 1 | STROBE | **16** · PF0 | **8** · PD0 |
| 2 | D0 | **19** · PA0 | **10** · PC0 |
| 3 | D1 | **20** · PA1 | **11** · PC1 |
| 4 | D2 | **1** · PA2 / TX | **12** · PC2 |
| 5 | D3 | **2** · PA3 / RX | **13** · PC3 |
| 6 | D4 | **3** · PA4 | **14** · PC4 |
| 7 | D5 | **4** · PA5 | **15** · PC5 |
| 8 | D6 | **5** · PA6 | **16** · PC6 |
| 9 | D7 | **6** · PA7 | **17** · PC7 |
| 10 | ACK | **10** · PA13 | **5** · PA1 |
| 11 | BUSY | **11** · PA14 via R3 (330 Ω) | NC |
| 12 | PE | **11** · PA14 via R4 (330 Ω) | NC |
| 13 | SELECT | NC | NC |
| 14 | AUTOFEED | **17** · PF1 | **19** · PD2 |
| 15 | ERROR | NC | NC |
| 16 | INIT | **8** · PA12 | **20** · PD3 |
| 17 | SELIN | **14** · PB7 | **1** · PD4 |
| 18–25 | GND | **7** · VSS | **7** · VSS |

### Power and audio

1. Connect all eight DB25 ground contacts (18–25) to MCU pin 7, supply ground and the jack sleeve.
2. Connect the +5 V wire to MCU pin 9. Keep the supply off. Do not connect +5 V to the DB25.
3. Install C1 (100 nF) close to pins 9 and 7. Install C7 at the supply input. Connect C2 from NRST to ground.
4. Assemble both audio filters as shown. Connect the positive leads of C5 and C6 to the filter nodes. Keep the audio wires away from the LPT and supply wires.
5. Check each connection with a meter. Check for a short between +5 V and ground before you apply power.
6. Disconnect the DB25 before [programming](#programming-and-recovery). Disconnect the programmer before the [DOS connection test](../dos/README.md#check-the-connection).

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

The prototype still needs physical tests. Check power, reset, programming and the DB25 connection first. Compare both audio channels at idle and during heavy LPT traffic.

## Regenerate the files

Create the `build` directory first. Run KiCad 10 from the repository root. The shared viewer needs all footprints, including DNP parts. Export its model without a variant filter.

```sh
kicad-cli sch erc --exit-code-violations -o build/erc.txt pcb/SND2LPT.kicad_sch
kicad-cli pcb drc --refill-zones --schematic-parity --exit-code-violations -o build/drc.txt pcb/SND2LPT.kicad_pcb
kicad-cli pcb export glb --force --include-tracks --include-pads --include-zones --include-silkscreen --include-soldermask -o build/SND2LPT.glb pcb/SND2LPT.kicad_pcb
```

Export one InteractiveHtmlBom file to `docs/ibom.html` with all 17 components. Include tracks and zones. Keep the default origin. Check the two quantity columns in `docs/bom.csv` against the named KiCad variants.

Follow the [render and export instructions](../case/README.md#regenerate-the-case) to update the images, interactive BOM and viewer.
