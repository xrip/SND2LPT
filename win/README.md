# SND2LPT Windows 3.1 / 3.11 / 95 / 98 Driver Kit

English · [Русский](README.ru.md)

This kit redirects Windows multimedia output and DOS-box sound-chip I/O to SND2LPT (PY32, CH32, or RP2040) on the parallel port.

[Download the Windows kit](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/SND2LPT-Windows.zip). Install all Windows components from the same release.
Windows 3.1 and 3.11 require 386 enhanced mode and `SND2LPT.386`. Windows 95 and 98 use `SND2LPT.VXD`.

The VxD reads the supported modes from the selected LPT port.
The switcher disables modes that the firmware lacks. Settings keeps your preferences for other images.
Without a valid reply, only **Off (Real Hardware)** remains available in the mode menu.
Check the port in **Settings**. Save the setting and open the menu again.

## Components

| File | Target | Purpose |
| --- | --- | --- |
| `SND2LPT.VXD` | Windows 95, 98 | Dynamic Ring-0 VxD (SDK `0x0400`). It traps ports, selects modes with PCVX and drives the Wave DAC through RTC IRQ8 or DSS at 7 kHz. |
| `SND2LPT.386` | Windows 3.1, 3.11 | Static Ring-0 VxD (SDK `0x030A`) for Windows 3.x enhanced mode |
| `SND2LPT.DRV` | Windows 3.1, 3.11, 95, 98 | 16-bit MMSYSTEM driver for General MIDI Out (`modMessage`) and Wave Out (`wodMessage`) |
| `SND2TRAY.EXE` | Windows 95, 98 | Tray switcher, firmware updater, Windows MIDI/Wave output menus and settings |
| `SND2WIN.EXE` | Windows 3.1, 3.11 | 16-bit minimized switcher with menu bar and Settings dialog |
| `OEMSETUP.INF` | Windows 3.1, 3.11 | Control Panel -> Drivers installer |
| `SND2LPT.INF` | Windows 95, 98 | Add New Hardware / Device Manager installer |

For Windows AdLib/OPL2 playback, use the built-in `MSADLIB.DRV`. It writes to `0x388-0x389`, and `SND2LPT.VXD` traps those ports when OPL2 mode is active.

For OPL3 games on RP2040, select mode 10. The driver traps `388–38B`. If an earlier installation retained the `3FF` mask, enable OPL3 in Settings.

For the [RP2040 Roland firmware](../rp2040/roland/README.md), select mode 11 (MT-32) or 12 (CM-32L). Both share `MidiPort`. The driver keeps the selected model and forwards SysEx messages during Windows MIDI playback. If the installer retained the older `7FF` mask, enable both devices in Settings.

During a mode switch the driver buffers up to 32 KiB of MIDI data. If you change the target mid-switch, the driver discards the previous target’s data. If Windows reports `MIDIERR_NOTREADY`, retry after the switch finishes.

## Install on Windows 95 / 98

1. Extract the kit to one directory. For a local build, use the files from `build/win/`.
2. Right-click `SND2LPT.INF`. Select **Install**.
   Alternatively, open **Control Panel → Add New Hardware → Have Disk**. Select `SND2LPT.INF`.
3. Restart Windows.
4. Click the tray icon. Select a device mode, open Settings or change the default MIDI or Wave output.

Windows loads `SND2LPT.VXD` from `WINDOWS\SYSTEM` and starts `SND2TRAY.EXE`.
If the VxD does not load at startup, the tray program loads it from `WINDOWS\SYSTEM` or its own directory.

## Update firmware

Use **Update firmware...** in `SND2TRAY.EXE` on Windows 95 or 98. Install the matching `SND2LPT.VXD` and restart Windows first.
For Windows 3.1 or 3.11, exit Windows and use [`SND2LPT FLASH` in DOS](../dos/README.md#firmware-updates).

1. Stop playback and close audio applications. Check the LPT address in **Settings**.
2. Right-click the tray icon. Select **Update firmware...**. This command remains available when no sound modes are available.
3. Select the file for your MCU and audio circuit. Check the path and LPT address in the confirmation window.
4. Select **Yes**. Keep the cable connected and the board powered until the update finishes.
5. After the restart, open the tray menu and select a supported mode.

| Board | Image for the tray |
| --- | --- |
| RP2040 GM.DLS, at least 4 MiB | `RP2040.UF2` for I2S or `RP2040PW.UF2` for PWM |
| RP2040 Roland, at least 2 MiB | `RP32LA.UF2` for I2S or `RP32LAPW.UF2` for PWM |
| PY32F003 | `SND2LPT.BIN` |
| CH32V003 with the VOXF loader | `CH32PSG.BIN`, `CH32OPL2.BIN` or `CH32MIDI.BIN` |

**Use a full [RP2040 UF2](../README.md#install-rp2040-firmware) to install a bank or change engines.** Use a matching BIN only to update the application.
The tray installs the new updater automatically on older SND2LPT RP2040 boards. The progress display starts again after the first restart.
A blank board needs [initial programming](../README.md#start-here). Install the CH32 loader with WCH-LinkE before you use the tray.

The VxD reserves the port during the update. If a bank transfer stops, wait at least five seconds and repeat the full UF2 update.
See [recovery and error messages](../dos/README.md#firmware-updates).

## Install on Windows 3.1 / 3.11

1. Copy `SND2LPT.DRV`, `SND2LPT.386`, `SND2WIN.EXE` and `OEMSETUP.INF` to one directory.
2. Open **Control Panel → Drivers → Add → Unlisted or Updated Driver**.
3. Select `OEMSETUP.INF`.
4. If necessary, add `device=snd2lpt.386` under `[386Enh]` in `SYSTEM.INI`.
5. Add `SND2WIN.EXE` to the StartUp group in Program Manager.
6. Restart Windows.

## Check the DB25 pins

1. Close audio programs. Reduce the volume. The test resets the sound device.
2. Open **Status / Test pins** in `SND2TRAY.EXE` or in the **Windows** menu of `SND2WIN.EXE`.
3. Click **Test pins**. The test works even when the board cannot report its modes.

The test drives each of the 12 inputs high and low. Read the DB25 numbers in the report.
For example, `02 D0 HIGH -> 3 LOW -> 3` means both changes on pin 2 reached the input for pin 3.
If pin 3 reports pin 2, check those wires for a swap.
A line that stays high or low can indicate a short or an open connection.

| Chip | Return lines |
| --- | --- |
| RP2040 | ACK (10), BUSY (11), PE (12), SELECT (13) and ERROR (15) |
| PY32 | ACK (10), BUSY (11) and PE (12). BUSY and PE share PA14, so the test cannot distinguish a swap between them. |
| CH32 | ACK (10) only |

**No echo** means the test could not read a valid return signal. Check the cable, power, firmware and LPT address.
A pass checks the digital signal paths. Check the audio output separately.

## MPU-401 playback in a DOS session

Use the Windows driver for games in a DOS session. Do not load the DOS TSR in that session.
Select MIDI (7), MT-32 (11) or CM-32L (12) for the installed firmware.
Set the same MPU port in the game and in Settings. The default base address is `330h`.

The VxD handles UART and [intelligent playback](../dos/README.md#mpu-401-playback).
It uses a Windows timer for timed tracks. It requests virtual IRQ 9 for the DOS session.
If Windows cannot allocate IRQ 9, games can still poll the status port.
Native Windows MIDI output uses the multimedia driver directly.

## Real MIDI and Real Sound Card Coexistence

**DOS games.** Select `Off (Real Hardware)` or a mode outside MIDI, MT-32 and CM-32L to release the MIDI ports.
Select a MIDI mode to capture the ports again.
On Windows 95/98, the driver calls `Remove_IO_Handler` for inactive ports.
On Windows 3.1, it calls `Disable_Global_Trapping`.

**Port conflicts.** If another VxD owns a port, SND2LPT cancels the new port traps.
The tray tooltip, Status dialog and Settings dialog show the port number.
Change the base address in Settings or select `Off (Real Hardware)`. For example, you can move MIDI to `0x300`.

**Windows output.** On Windows 95/98, open `Windows MIDI Output` or `Windows Wave Output` in `SND2TRAY.EXE`.
Select SND2LPT or an installed sound card as the default device.
On Windows 3.1, open **Control Panel → MIDI Mapper** from `SND2WIN.EXE`.

**Automatic switching.** The default settings require manual mode selection. This prevents Windows sounds from interrupting a DOS game.
For automatic selection, enable the applicable option in the tray menu or Settings.

- `Auto-switch to MIDI on playback`
- `Auto-switch to Wave DAC on playback`

An automatic MIDI request returns Busy during Wave playback. A Wave request returns Busy during timed MPU-401 playback.
Stop the active stream before you retry. A manual mode change or a settings update can stop playback to check the board again.
If the board no longer replies, the driver selects Off.

## Configuration (`SYSTEM.INI` `[SND2LPT]`)

| Key | Default | Meaning |
| --- | --- | --- |
| `LptPort` | `378` | Parallel port base address (hex) |
| `Mode` | `7` | Active mode (`0`-`12`, or `255` for Off) |
| `EnabledMask` | `1FFF` | Bitmask of enabled devices (`0`-`12`) |
| `Opl2Port` | `388` | Shared base for OPL2 (2 ports) and OPL3 (4 ports) |
| `TndPort` | `C0` | Tandy base port (1 port) |
| `CmsPort` | `220` | CMS base port (16 ports) |
| `MidiPort` | `330` | MPU-401 base address for UART and intelligent playback (2 ports) |
| `SidPort` | `280` | SID base port (32 ports) |
| `AyPort` | `220` | Sound Master / AY8930 base port (16 ports) |
| `SidEnt` | `0` | Trap `0x200` returning `0xA5` when SID is active |
| `WaveDac` | `1` | Wave DAC mode (`0`=Covox, `1`=Stereo-On-1, `3`=DSS) |
| `WaveRate` | `8192` | RTC IRQ8 rate (`8192` or `16384`) |
| `AutoMidi` | `0` | Auto-switch to MIDI on Windows MIDI output |
| `AutoWave` | `0` | Auto-switch to Wave DAC on Windows Wave output |

## Build and Verify

The build requires Open Watcom 2.0 (default `E:\WATCOM`), Python 3, and 32-bit MinGW GCC for host tests.

```powershell
pwsh -File win\build.ps1
python win\tests\check_binaries.py build\win
gcc -O2 -Wall -Wextra -Werror -o build\test_win_core.exe win\tests\test_win_core.c win\common\snd2lpt_core.c common\mpu401.c
gcc -O2 -Wall -Wextra -Werror -o build\test_win_vxd.exe win\tests\test_win_vxd.c win\common\snd2lpt_core.c common\mpu401.c
build\test_win_core.exe
build\test_win_vxd.exe
```
