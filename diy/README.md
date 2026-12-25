# SND2LPT on perfboard

**Choose the MCU before you solder the adapter.** Pin 1 goes to F12 for PY32 and L3 for CH32. The CH32 adapter rotates 180° on the same grid. Both use the 0.65 mm face.

| | PY32F003F18P6TU | CH32V003F4P6 |
| --- | --- | --- |
| Components | [![PY32 top](assembly.png)](placement.png) | [![CH32 top](ch32/assembly.png)](ch32/placement.png) |
| Jumpers | [![PY32 underside](underside.png)](underside.png) | [![CH32 underside](ch32/underside.png)](ch32/underside.png) |
| Guide | [PDF](workshop.pdf) · [1:1 template](template.png) | [PDF](ch32/workshop.pdf) · [1:1 template](ch32/template.png) |
| Parts | [Placement](placement.png) · [DB25](connector.png) · [Cuts](cuts.csv) | [Placement](ch32/placement.png) · [DB25](ch32/connector.png) · [Cuts](ch32/cuts.csv) |
| Wiring | [Power](supply.png) · [Data](data.png) · [Control](control.png) · [Audio](audio.png) | [Power](ch32/supply.png) · [Data](ch32/data.png) · [Control](ch32/control.png) · [Audio](ch32/audio.png) |
| Supply at U1 | F4 +5 V, F6 GND | L11 +5 V, L9 GND |
| J4 | F14 +5 V, G14 GND, H14 TX, I14 RX | D1 +5 V, E1 GND, F1 SWIO, G1 NRST |
| MODE | R11 +5 V, R13 PF4 | R11 GND, R13 PA2 |
| Open DB25 pins | 13, 15 | 11, 12, 13, 15 |

Open `diy/viewer.html`. Select the chip in the header. The guide and cut list change with the model.

Both perfboard layouts use U1, a MODE button and a four-pin J4. The [PCB](../pcb/README.md) uses a six-pin header. Use only the coordinates in this guide for perfboard. The power input is a two-pin header. The stereo jack connects by a short cable. You can also solder both cables directly to the holes. Mount the DB25 by its flange. Support the board separately. The drawing omits the support and external cables.

Open **BOM** to find a part by reference and hole coordinates. Click a row to highlight it, or click a part in 3D to find its row. Press Escape to clear the selection. In **Layers**, choose **Wiring** to see the underside. Hide individual jumper groups to follow the connections. **Explode** separates the assembly and wiring groups.

To use the viewer offline, keep the repository layout and open `diy/viewer.html` in a browser. It uses the shared scripts and stylesheet in `docs/`.

## Programming

Disconnect the DB25. Use one supply. Leave the adapter power lead open if J2 supplies power.

- PY32 uses F14 through I14 for UART programming. Hold MODE during reset for the ROM loader. Release it after reset.
- CH32 uses E1 for ground and F1 for SWIO. G1 is reset. Use [WCH-LinkE](../ch32/README.md) for initial programming.
- After installation, use the same [DOS commands](../dos/README.md) as the PCB. The temporary BOOT link in the PCB guide corresponds to the MODE button here.

## Check the parts before soldering

- Use a green 40 × 60 mm plated-through perfboard with a 14 × 20 grid, 2.54 mm pitch and 12 separate edge fingers. The grid count comes from the [reference photo](https://encrypted-tbn0.gstatic.com/images?q=tbn:ANd9GcR1z4nEw59qXTr5A9xZjMjxNaWDl7iZ780j6Ur4oLRlaEXwlFPrhnJAkSw8&s=10). The outline and margins are nominal. No board cut is necessary if this grid fits.
- Print page 2 of the PDF at 100%. Check the 50 mm bar. Overlay the board and [adapter](https://ampero.ru/files/images/products/1944/gallery_nbvfnhcx.jpeg). Check for six spaces between the header rows. Solder the MCU to the 0.65 mm face. Align the pin 1 marks on the MCU and adapter. Check the pin 1 position in the table.
- Use a male DB25 with solder cups. Check the molded pin numbers. The [NorComp plug drawing](https://s3.amazonaws.com/snapeda/datasheet/171-025-103L001_NorComp.pdf) gives a 2.77 mm pitch. Center the first twelve upper contacts above the twelve fingers. Their outer centers differ by about 1.26 mm per side. Use short links to accommodate the difference. Insulate the open pins for your variant.
- Check for copper connections between fingers, between faces and from fingers to holes. Keep the lower links insulated over the fingers and row A. A board with common rails requires a different layout.
- Use small 1/8 W or compact 1/4 W axial resistors. Use two strips of ten 2.54 mm header pins for U1. Use a two-pin normally open button with 5.08 mm lead spacing. The PDF lists the other values and dimensions.

## Assembly order

1. Mark A1 on both faces. With the connector at the top, A1 is on the left on the component face and on the right on the solder face.
2. Use the DB25 drawing for your variant. For PY32, connect pins 1 through 12. For CH32, connect pins 1 through 10. Connect the lower row as shown. Solder the 30 mm ground wire to each pad from B1 through B8.
3. Install the low parts first. Omit R3 and R4 on CH32. Use insulated wire at crossings. Solder only the marked endpoints. Use hole R5 for the audio return. Keep this wire separate until it reaches F6 on PY32 or M9 on CH32.
4. Disconnect power. Check continuity before you install U1. Check for shorts between +5 V and ground. Check C5 and C6 polarity. Connect the jack sleeve to T5. Connect the tip to T6. Connect the ring to T4.
5. Install U1. Use one regulated 5 V supply. Disconnect DB25 before you connect a programmer. Disconnect the programmer before LPT use.
6. Use the [PY32 instructions](../README.md) or [CH32 instructions](../ch32/README.md) for your chip.

The layout script checks the common signal connections against the KiCad netlist. The perfboard omits C7. The renders illustrate assembly. The board dimensions, noise performance, mechanical support and solder clearances still need a physical test.

## Rebuild from the repository root

Use Python 3.11 with sexpdata, reportlab, pymupdf and bpy 4.5.3. The scripts read `pcb/SND2LPT.kicad_pcb`. They select the MCU and map the perfboard header and button separately. These commands build the CH32 files in `diy/ch32/`. Omit `--ch32` to build the PY32 files in `diy/`.

```sh
python diy/layout.py --ch32
python diy/guide.py --ch32
python diy/render.py --ch32
python diy/render.py --ch32 --viewer
```
