# PY32VOX on green perfboard

**[Open the 3D viewer](https://xrip.github.io/py32vox/diy/viewer.html)** · [Workshop PDF](workshop.pdf) · [Parts placement](placement.png) · [DB25 links](connector.png) · [Wire cuts](cuts.csv)

| Component side | Solder side |
| --- | --- |
| ![Top with adapter and filters](assembly.png) | ![Bottom with jumper wires](underside.png) |

This build uses the same firmware and signal connections as the KiCad board. The power input is a two-pin header. The stereo jack connects by a short cable. You can also solder both cables directly to the holes. Mount the DB25 by its flange. Support the board separately. The drawing leaves the support and external cables out.

Open **BOM** to find a part by reference and hole coordinates. Click a row to highlight it, or click a part in 3D to find its row. Press Escape to clear the selection. In **Layers**, choose **Wiring** to see the underside. Hide individual jumper groups to follow the connections. **Explode** separates the assembly and wiring groups.

To use the viewer offline, keep the repository layout and open `diy/viewer.html` in a browser. It uses the shared scripts and stylesheet in `docs/`.

## Check the parts before soldering

- Use a green 40 × 60 mm plated-through perfboard with a 14 × 20 grid, 2.54 mm pitch and 12 separate edge fingers. The grid count comes from the [reference photo](https://encrypted-tbn0.gstatic.com/images?q=tbn:ANd9GcR1z4nEw59qXTr5A9xZjMjxNaWDl7iZ780j6Ur4oLRlaEXwlFPrhnJAkSw8&s=10). The outline and margins are nominal. No board cut is necessary if this grid fits.
- Print page 2 of the PDF at 100%. Verify the 50 mm bar. Overlay the board and [adapter](https://ampero.ru/files/images/products/1944/gallery_nbvfnhcx.jpeg). Check for six spaces between the header rows. Solder the MCU to the 0.65 mm face. Align the pin 1 marks on the MCU and adapter. Pin 1 goes to F12.
- Use a male DB25 with solder cups. Check the molded pin numbers. The [NorComp plug drawing](https://s3.amazonaws.com/snapeda/datasheet/171-025-103L001_NorComp.pdf) gives a 2.77 mm pitch. Center the twelve used upper contacts above the twelve fingers. Their outer centers differ by about 1.26 mm per side. Use short links to accommodate the difference. Insulate unused pins 13 and 15.
- Check for copper connections between fingers, between faces and from fingers to holes. Keep the lower links insulated over the fingers and row A. A board with common rails requires a different layout.
- Use small 1/8 W or compact 1/4 W axial resistors. Use two strips of ten 2.54 mm header pins for U1. Use a two-pin normally open button with 5.08 mm lead spacing. The PDF lists the other values and dimensions.

## Assembly order

1. Mark A1 on both faces. With the connector at the top, A1 is on the left on the component face and on the right on the solder face.
2. Make the [upper and lower links](connector.png). For the upper row you can run one continuous tinned wire from each cup through its finger to its A hole. Solder it at all three points. Use a single 30 mm ground wire across B1 through B8. Solder each pad. The CSV includes a trimming allowance.
3. Install the low parts first. Check [power and returns](supply.png), [data](data.png), [control](control.png) and [audio](audio.png) as you add each group. Use thin insulated hookup wire for crossings. The routes show suggested bends. Solder only the marked endpoints. Keep the two PWM filters close to U1. Keep the audio ground wire from R5 to F6 separate from the connector return.
4. With power off and U1 out, check continuity against the table. Check for shorts between +5 V and ground. Check the polarity of C5 and C6. Fit U1 last. The jack sleeve goes to T5, tip to T6 and ring to T4.
5. Use one regulated 5 V supply at a time. Disconnect DB25 for UART programming. Disconnect the UART adapter before LPT use. Follow the [main wiring guide](../README.md) for host voltage compatibility. Connect the audio cable to a line input.

The layout script compares the wiring to the connected pads in the KiCad design. The renders illustrate assembly. The board dimensions, noise performance, mechanical support and solder clearances still need a physical test.

## Rebuild from the repository root

Use Python 3.11 with sexpdata, reportlab, pymupdf and bpy 4.5.3. The scripts read pcb/py32vox.kicad_pcb.

```sh
python diy/layout.py
python diy/guide.py
python diy/render.py
python diy/render.py --viewer
```
