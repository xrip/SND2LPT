# SND2LPT for DOS

English · [Русский](README.ru.md)

Copy [SND2LPT.COM](SND2LPT.COM) to the DOS PC. The same file supports PY32, CH32 and RP2040. Run `SND2LPT LIST` for device names. Check the [mode table](../README.md#sound-modes) for your firmware edition.

## Commands

```text
SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]
SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] DIAG | PINS
SND2LPT STATUS | UNLOAD | LIST | HELP
SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] FLASH <FILE.BIN>
```

LPT1 is the default. Use `LPT2` or `LPT3` for another BIOS port. Use `ADDR378` to specify the physical LPT address in hexadecimal. `PORTxxx` sets the I/O address of the emulated sound card. A bare hexadecimal number also works.

```bat
SND2LPT LPT1 OPL2
SND2LPT STATUS
SND2LPT UNLOAD
```

`STATUS` reads the resident driver configuration. It cannot read the active hardware mode. A mode request can succeed on the PC even if the board has no power.

## Resident driver

Modes 0–3 use direct LPT output. Modes 4–9 can use a resident driver (TSR) for games that write to sound card ports. The TSR requires a 386 or later CPU and EMM386 4.46+ or QEMM 7.03+. For EMM386, a typical CONFIG.SYS entry is `DEVICE=C:\DOS\EMM386.EXE NOEMS`.

| Device | Default ports | Notes |
| --- | --- | --- |
| OPL2 | 388–389 | [ADPATCH](https://github.com/pdewacht/adlipt) for compatible games |
| TND | 0C0 | Alias TANDY |
| CMS | 220–22F | Game Blaster |
| MIDI | 330–331 | Alias S2P. Use [SoftMPU](https://github.com/pdewacht/softmpu) for intelligent mode. |
| SID | 280–29F | PY32 and RP2040. Alias SSI. Add ENT for port 200. |
| AY | 220–22F | Aliases CSM and SM |

The utility unloads an existing SND2LPT driver before it selects a new mode. Use `NOTSR` for native LPT software or external drivers. On older CPUs, the utility skips TSR installation. Some protected-mode games bypass I/O traps. For DOS games running inside Windows 3.1/95/98, use the [Windows driver kit](../win/README.md) instead of this TSR.

```bat
SND2LPT AY 240
SND2LPT SID 280 ENT
SND2LPT MIDI NOTSR
SOFTMPU.EXE /MPU:330 /OUTPUT:LPT1
```

## Check the connection

Stop playback. Reduce the volume. Disconnect the programmer before you connect the LPT port.

- **All MCUs**. Run `SND2LPT PINS` to drive one output high at a time. Measure the DB25 pin relative to ground. Press a key to advance. Press Esc to finish. On CH32, use the [pin map](../docs/pinout.svg) instead of the PY32 GPIO labels. On RP2040, check the pin mapping in [rp2040_hal.h](../rp2040/rp2040_hal.h).
- **PY32 and RP2040**. Run `SND2LPT DIAG` to check the 12 inputs and three status connections. The test interrupts playback. After the test, DOS requests the resident driver mode or OPL2 if the port has no driver.

| Result | Meaning |
| --- | --- |
| PASS | All 12 input tests and three return paths passed. DIAG returns error level 0. |
| HIGH or LOW with all outputs at the opposite level | Check the listed pins for an open wire or short. |
| FAIL -> 05 / 05 on pin 04 | Both changes reached the input for pin 5. Check pin 5 for the reverse connection. |
| none / none | The MCU saw no change. |
| wrong source | Check PA13 and PA14 for a swap. |
| Lost echo | The board stopped responding. Check the connections. |
| No echo | DOS tries basic checks with Stereo, Tandy and FTL. These checks return error level 1 even if all three respond. |

If a wiring fault blocks entry, use [manual entry on the PY32 PCB](../pcb/README.md#manual-entry-for-py32-diagnostics).

BUSY and PE share PA14. DIAG cannot detect a swap between these two wires. A missing R3 or R4 causes a missing return path. The test cannot check individual ground wires, audio quality or timing under load.

## MT-32 program mapping

MIDI starts in General MIDI mode. The prefix `F0 41 xx 16 12` selects approximate GM instruments for later MT-32 Program Change messages. The default pitch-bend range changes from 2 to 12 semitones. The parser ignores custom timbre data and checksums.

GS (`F0 41 xx 42 12`), GM On (`F0 7E xx 09 01`), GM2 On (`F0 7E xx 09 03`) and the MPU reset command restore GM mapping. Here `xx` is the device ID.

## Firmware updates

Use this command only on a board that already has a compatible LPT loader. For a blank chip, use [PY32 UART](../README.md#install-py32-firmware), [CH32 SWIO](../README.md#install-ch32-firmware), or [RP2040 USB BOOTSEL](../README.md#install-rp2040-firmware). See the [DOS update procedure](../README.md#update-firmware-from-dos) for files, commands and recovery.

The command uses the eight data lines, INIT and ACK. The MCU reports the target and page size. The loader checks each written page. PY32 and RP2040 use 128-byte pages. CH32 uses 64-byte pages.

For RP2040, run `SND2LPT FLASH RP2040.BIN` (I2S) or `SND2LPT FLASH RP2040_PWM.BIN` (PWM). The board first receives the complete image in RAM. Then it writes and checks the flash and restarts. If the transfer stops, the board returns to its installed firmware after 5 seconds. The image limit is 64 KB.

| Message | Action |
| --- | --- |
| No LPT loader reply | Check the port, cable and installed firmware. Use the initial programmer if the loader cannot start. |
| Invalid device information | Check INIT, ACK and ground. Check the loader version. |
| Firmware architecture does not match | Select the correct image. The target may still be in the loader. |
| Page check failed | Record the page number. Keep power connected. Retry if the loader responds. |
| Flash write failed | RP2040 only. Keep the power on and run `FLASH` again. If the board lost power, use BOOTSEL. |
| No valid restart reply | Check whether the application starts before you select a mode. |
