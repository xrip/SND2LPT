# SND2LPT for DOS

English · [Русский](README.ru.md)

Copy [SND2LPT.COM](SND2LPT.COM) to the DOS PC. Use the matching firmware for PY32, CH32 or RP2040.
Run `SND2LPT LIST` to see which [sound modes](../README.md#sound-modes) the board supports.

## Commands

```text
SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] [SET] <DEVICE> [PORTxxx] [ENT] [NOTSR]
SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] LIST | DIAG | PINS
SND2LPT STATUS | UNLOAD | HELP
SND2LPT [LPT1|LPT2|LPT3|ADDRxxx] FLASH <FILE.BIN|FILE.UF2>
```

LPT1 is the default. Use `LPT2` or `LPT3` for another BIOS port. Use `ADDR378` to specify the physical LPT address in hexadecimal. `PORTxxx` sets the I/O address of the emulated sound card. A bare hexadecimal number also works.

```bat
SND2LPT LPT1 OPL2
SND2LPT STATUS
SND2LPT UNLOAD
```

`STATUS` reads the resident driver configuration. Use `LIST` to query the board on the selected port, for example `SND2LPT LPT2 LIST`.

| LIST result | Meaning |
| --- | --- |
| `[available]` | The installed firmware supports the mode. |
| `[requires different firmware]` | The chip supports the mode in another image. For example, install the Roland image for MT-32 on RP2040. |
| `[requires another chip]` | No firmware for this chip supports the mode. For example, OPL3 needs an RP2040. |

The utility checks the reply on ACK before each mode change, including `NOTSR`.
An unavailable mode or an invalid reply returns error level 1. The current TSR stays loaded.
Check the LPT address, cable and power. Update older firmware before selecting a mode.
You can still use `DIAG`, `PINS` and `FLASH` without a valid mode list.

## Resident driver

Modes 0–3 use direct LPT output. Modes 4–12 can use a resident driver (TSR) for games that write to sound card ports.
The TSR needs a 386 or later CPU and one of these memory managers to intercept port access.

- EMM386 4.46 or later. A typical `CONFIG.SYS` entry is `DEVICE=C:\DOS\EMM386.EXE NOEMS`.
- QEMM 7.03 or later.
- JEMM386 with [QPIEMU](https://github.com/Baron-von-Riedesel/Jemm/blob/master/JLM/QPIEMU/QPIEMU.txt).
  After JEMM386 starts, run `JLOAD QPIEMU.DLL`. SND2LPT calls the QPI interface directly. `STATUS` identifies this interface as QEMM.

| Device | Default ports | Notes |
| --- | --- | --- |
| OPL2 | 388–389 | [ADPATCH](https://github.com/pdewacht/adlipt) for compatible games |
| OPL3 | 388–38B | RP2040 only. Two YMF262 register banks. |
| TND | 0C0 | Alias TANDY |
| CMS | 220–22F | Game Blaster |
| MIDI | 330–331 | Alias S2P. The TSR supports [MPU-401 playback](#mpu-401-playback). |
| MT32, CM32L | 330–331 | Modes 11 and 12 require the [Roland firmware](../rp2040/roland/README.md) for RP2040. |
| SID | 280–29F | PY32 and RP2040. Alias SSI. Add ENT for port 200. |
| AY | 220–22F | Aliases CSM and SM |

The utility unloads an existing SND2LPT driver before it selects a new mode. Use `NOTSR` for native LPT software or external drivers. On older CPUs, the utility skips TSR installation. Some protected-mode games bypass I/O traps. For DOS games running inside Windows 3.1/95/98, use the [Windows driver kit](../win/README.md) instead of this TSR.

```bat
SND2LPT OPL3
SND2LPT AY 240
SND2LPT SID 280 ENT
SND2LPT MIDI
```

Use `SND2LPT OPL3 NOTSR` with native OPL3LPT software. On the falling edge of INIT, STROBE low selects an address and SELIN selects its bank. STROBE high writes data to the last address. Use SND2LPT to select the mode. The PicoVox OPL3 mode code selects MIDI here.

## Check the connection

Stop playback. Reduce the volume. Disconnect the programmer before you connect the LPT port.

**All MCUs**

1. Run `SND2LPT PINS` to drive one output high at a time.
2. Measure the DB25 pin relative to ground.
3. Press a key to advance. Press Esc to finish.

For CH32, use the [pin map](../docs/pinout.svg) instead of the PY32 GPIO labels.
For RP2040, use the pin numbers in [rp2040_hal.h](../rp2040/rp2040_hal.h).

**Automatic pin test**

Run `SND2LPT DIAG` to test the 12 inputs. The test interrupts playback.
CH32 returns data on ACK. PY32 and RP2040 also return data on BUSY and PE.
For RP2040, the [Windows pin test](../win/README.md#check-the-db25-pins) also checks SELECT and ERROR.
After a pass, DOS requests the resident mode or OPL2 if no TSR is present. It skips modes the firmware cannot select.

| Result | Meaning |
| --- | --- |
| PASS | All 12 inputs and the expected return lines responded. DIAG returns error level 0. |
| HIGH or LOW with all outputs at the opposite level | Check the listed pins for an open wire or short. |
| FAIL -> 05 / 05 on pin 04 | Both changes reached the input for pin 5. Check pin 5 for the reverse connection. |
| none / none | The MCU saw no change. |
| wrong source | Check the DB25 return lines for crossed wires. |
| Lost echo | The board stopped responding. Check the connections. |
| No valid response | Check power, the LPT address and the wiring. Use PINS for a manual check. |

If a wiring fault blocks entry, use [manual entry on the PY32 PCB](../pcb/README.md#manual-entry-for-py32-diagnostics).

On PY32, BUSY and PE share PA14. DIAG cannot detect a swap between those two wires. Check R3 and R4 if a return line fails.
The test cannot check individual grounds, audio quality or timing under load.

## MPU-401 playback

Modes 7, 11 and 12 use the MPU-401 interface in `SND2LPT.COM`. The interface handles UART and intelligent playback.
The game selects the protocol with commands to the MPU. The selected firmware determines the sound.

1. For General MIDI, run `SND2LPT MIDI` with a compatible multi-device image.
   For the Roland image, run `SND2LPT MT32` or `SND2LPT CM32L`.
2. Select the same device in the game.
3. Set the MPU port to `330h` unless you chose a different base address.

For example, use these commands for Day of the Tentacle with the MT-32.

```bat
SND2LPT MT32
TENTACLE.EXE r330
```

The DOS driver handles the following playback functions.

- Reset, UART selection, status, acknowledgments and version queries
- Direct MIDI messages, running status and SysEx
- Eight timed tracks, conductor commands, tempo, time base and clock requests

The controller starts in intelligent mode. Command `3Fh` selects UART. Command `FFh` resets the controller.
The synthesis engine receives MIDI through the S2P link. The interface has no MIDI input or recording function.

**Timer and interrupts.** The TSR uses the real-time clock (RTC) at 1,024 Hz for timed playback.
If another program uses RTC interrupts, SND2LPT leaves the RTC unchanged. Timed tracks then cannot advance.
UART playback does not need this timer.

Games can poll the status port. For games that install an IRQ 2 or IRQ 9 handler, the TSR can call the new handler.
This software notification does not drive a physical interrupt line.
Close the game before you run `SND2LPT UNLOAD`.

Use the built-in driver first. If a game needs an external MPU implementation, select `NOTSR` to release the ports.
For example, the [S2P version of SoftMPU](https://github.com/pdewacht/softmpu#readme) supports this alternative on LPT1.

```bat
SND2LPT MT32 NOTSR
SOFTMPU.EXE /MPU:330 /OUTPUT:LPT1
```

Omit SoftMPU's [`/MT32` option](https://github.com/pdewacht/softmpu/blob/master/SRC/MIDI.C#L573-L607) with the Roland image.
That option sends extra bank and pitch commands for DreamBlaster.

## Roland MT-32 and CM-32L on RP2040

With the Roland firmware, `SND2LPT MT32` selects MT-32 1.07.
`SND2LPT CM32L` selects CM-32L 1.02. Both models use the Roland PCM bank and accept user timbres through SysEx DT1.
The eight melodic parts start on channels 2–9. Rhythm uses channel 10.
For software that writes directly to S2P, add `NOTSR`.

## MT-32 program mapping

On the multi-device builds, MIDI starts in General MIDI mode. The prefix `F0 41 xx 16 12` selects approximate GM instruments for later MT-32 Program Change messages. The default pitch-bend range changes from 2 to 12 semitones. The parser ignores custom timbres.

Both RP2040 firmware types accept [MT-32 System DT1 writes](https://www.dosdays.co.uk/topics/images/dusko_mt32/Roland%20MT-32%20Midi%20Implementation.pdf#page=8) to addresses `10 00 0D` through `10 00 15`. These set the receive channels for parts 1–8 and rhythm. Values `00`–`0F` select channels 1–16. Value `10` disables a part. Multiple parts can share a channel.

The RP2040 GM.DLS engine accepts all 16 channels until the first valid assignment. A partial write starts with channels 2–9 for the eight melodic parts and channel 10 for rhythm. Later writes change only the specified parts. The firmware checks the Roland checksum before it changes assignments.

To move part 1 to channel 1, send `F0 41 10 16 12 10 00 0D 00 63 F7`.

In General MIDI mode, GS (`F0 41 xx 42 12`), GM On (`F0 7E xx 09 01`), GM2 On (`F0 7E xx 09 03`) and the MPU reset command restore GM program and channel mapping. Here `xx` is the device ID.

## Firmware updates

Use a real DOS session with the current `SND2LPT.COM`. In Windows 95 or 98, use [Update firmware](../win/README.md#update-firmware) in the tray.
The board must already have a working SND2LPT application with LPT update support. CH32 also needs the VOXF loader.
For a blank chip, use [PY32 UART](../README.md#install-py32-firmware), [CH32 SWIO](../README.md#install-ch32-firmware) or [RP2040 USB BOOTSEL](../README.md#install-rp2040-firmware).

### Choose an image

| Target | File | What changes |
| --- | --- | --- |
| RP2040 GM.DLS, 4 MiB or more | `RP2040.UF2` for I2S or `RP2040PW.UF2` for PWM | Application and full GM bank |
| RP2040 Roland, 2 MiB or more | `RP32LA.UF2` for I2S or `RP32LAPW.UF2` for PWM | Application and shared MT-32 / CM-32L bank |
| RP2040 with the matching bank | The same name with `.BIN` | Application only, up to 64 KiB |
| PY32F003 | `SND2LPT.BIN` | Application |
| CH32V003 | `CH32PSG.BIN`, `CH32OPL2.BIN` or `CH32MIDI.BIN` | Application, up to 16 KiB |

For a board with the old sine firmware, install the **full UF2** for the new engine. Use the current [RP2040 build](../README.md#install-rp2040-firmware).
The GM and Roland banks share flash offset `0x10000`. Every change between them requires a full UF2.
To switch between MT-32 and CM-32L, select the other mode without a firmware update.

### Install through LPT

1. Stop playback. Copy the image and `SND2LPT.COM` to the DOS PC.
2. For Roland I2S, run `SND2LPT FLASH RP32LA.UF2`. For another file, substitute its name. For LPT2, use `SND2LPT LPT2 FLASH RP32LA.UF2`.
3. Keep the power and cable connected. Wait for `Loader accepted the restart command.`
4. Run `SND2LPT LIST`. Select a supported mode, for example `SND2LPT MT32`.

The utility unloads the TSR and checks the UF2 block addresses and bank size before starting the loader.
The transfer uses D0–D7, INIT and ACK. CH32 accepts 64-byte pages. PY32 and RP2040 accept 128-byte pages.
The RP2040 stages the program in RAM, writes the bank in 4 KiB sectors and verifies the writes.
An older RP2040 loader accepts only the program. The utility installs the new loader first, waits for a restart and continues automatically.
Check flash capacity before starting. On a board with the old loader, the new application checks capacity after that first restart.

**Recovery.** If a bank transfer stops, wait at least five seconds and retry with the full UF2.
A partial bank can disable MIDI even when the application still starts. The update does not restore the previous bank.
If the application cannot start, use the initial programming method.

| Message | Action |
| --- | --- |
| No LPT loader reply | Check the port, cable and installed firmware. Use the initial programmer if the loader cannot start. |
| Invalid device information | Check INIT, ACK and ground. Check the loader version. |
| Firmware architecture does not match | Select the image for your MCU. The target may still be in the loader. |
| Invalid UF2 / Use a new SND2LPT UF2 | Generate a new full image from the matching build. Older UF2 files lack the bank update information. |
| Flash too small or unknown | Check the flash chip and its capacity. Use a board with enough flash for the selected bank. |
| Flash write failed / LPT handshake timeout | Keep power connected. Check the cable and repeat the update. For an interrupted bank update, use the full UF2. |
| No valid restart reply | Check whether the application starts before you select a mode. |
