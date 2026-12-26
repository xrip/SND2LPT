# SND2LPT Windows 3.1 / 3.11 / 95 / 98 Driver Kit

English · [Русский](README.ru.md)

This kit redirects Windows multimedia output and DOS-box sound-chip I/O to SND2LPT (PY32, CH32, or RP2040) on the parallel port.

## Components

| File | Target | Purpose |
| --- | --- | --- |
| `SND2LPT.VXD` | Windows 95, 98 | Dynamic Ring-0 VxD (SDK `0x0400`): traps chip ports, sends PCVX mode switches, drives Wave DAC (RTC IRQ8 or DSS 7 kHz) |
| `SND2LPT.386` | Windows 3.1, 3.11 | Static Ring-0 VxD (SDK `0x030A`): same driver built for Windows 3.x enhanced mode |
| `SND2LPT.DRV` | Windows 3.1, 3.11, 95, 98 | 16-bit MMSYSTEM driver: General MIDI Out (`modMessage`) and Wave Out (`wodMessage`) |
| `SND2TRAY.EXE` | Windows 95, 98 | 32-bit taskbar tray switcher with Windows MIDI/Wave output submenus and Settings dialog |
| `SND2WIN.EXE` | Windows 3.1, 3.11 | 16-bit minimized switcher with menu bar and Settings dialog |
| `OEMSETUP.INF` | Windows 3.1, 3.11 | Control Panel -> Drivers installer |
| `SND2LPT.INF` | Windows 95, 98 | Add New Hardware / Device Manager installer |

For Windows AdLib/OPL2 playback, use the built-in `MSADLIB.DRV`. It writes to `0x388-0x389`, and `SND2LPT.VXD` traps those ports when OPL2 mode is active.

## Install on Windows 95 / 98

1. Copy the contents of `build/win/` to one directory or floppy image.
2. Right-click `SND2LPT.INF` and select **Install**, or use Control Panel -> Add New Hardware -> Have Disk and select `SND2LPT.INF`.
3. Restart Windows so `SND2LPT.VXD` loads from `WINDOWS\SYSTEM` and `SND2TRAY.EXE` starts in the tray. If `SND2LPT.VXD` is not yet loaded at boot, `SND2TRAY.EXE` loads it dynamically from `WINDOWS\SYSTEM` or from its own directory.
4. Click the tray icon to select a device mode, open Settings, or switch the default Windows MIDI or Wave output.

## Install on Windows 3.1 / 3.11

1. Copy `SND2LPT.DRV`, `SND2LPT.386`, `SND2WIN.EXE`, and `OEMSETUP.INF` to one directory.
2. Open Control Panel -> Drivers -> Add -> Unlisted or Updated Driver, and select `OEMSETUP.INF`.
3. If needed, add `device=snd2lpt.386` under `[386Enh]` in `SYSTEM.INI`.
4. Add `SND2WIN.EXE` to the StartUp group in Program Manager.
5. Restart Windows.

## Real MIDI and Real Sound Card Coexistence

- **DOS games**: Select `Off (Real Hardware)` or a non-MIDI mode in the tray menu to release the MIDI I/O port trap (`0x330`). Select `MIDI` to claim it again. On Windows 95/98, inactive ports are removed with `Remove_IO_Handler`. On Windows 3.1, inactive ports use `Disable_Global_Trapping`.
- **Port conflicts**: If another VxD owns the requested port, `SND2LPT.VXD` rolls back the trap and reports the conflict port in the tray tooltip, Status dialog, and Settings dialog. Change the chip base port in Settings (for example, move MIDI to `0x300`) or select `Off (Real Hardware)`.
- **Windows MIDI / Wave Output**: On Windows 95/98, open the `Windows MIDI Output` or `Windows Wave Output` submenu in `SND2TRAY.EXE` to switch the default Windows mapper between SND2LPT and any installed sound card in one click. On Windows 3.1, open Control Panel -> MIDI Mapper from `SND2WIN.EXE`.
- **Auto-switch**: By default, mode switching is manual so Windows sound events do not interrupt an active DOS game. Enable `Auto-switch to MIDI on playback` or `Auto-switch to Wave DAC on playback` in the tray menu or Settings if you want automatic switching.

## Configuration (`SYSTEM.INI` `[SND2LPT]`)

| Key | Default | Meaning |
| --- | --- | --- |
| `LptPort` | `378` | Parallel port base address (hex) |
| `Mode` | `7` | Active mode (`0`-`9`, or `255` for Off) |
| `EnabledMask` | `3FF` | Bitmask of enabled devices (`0`-`9`) |
| `Opl2Port` | `388` | OPL2 base port (2 ports) |
| `TndPort` | `C0` | Tandy base port (1 port) |
| `CmsPort` | `220` | CMS base port (16 ports) |
| `MidiPort` | `330` | MPU-401 UART base port (2 ports) |
| `SidPort` | `280` | SID base port (32 ports) |
| `AyPort` | `220` | Sound Master / AY8930 base port (16 ports) |
| `SidEnt` | `0` | Trap `0x200` returning `0xA5` when SID is active |
| `WaveDac` | `1` | Wave DAC mode (`0`=Covox, `1`=Stereo-On-1, `3`=DSS) |
| `WaveRate` | `8192` | RTC IRQ8 rate (`8192` or `16384`) |
| `AutoMidi` | `0` | Auto-switch to MIDI on Windows MIDI output |
| `AutoWave` | `0` | Auto-switch to Wave DAC on Windows Wave output |

## Build and Verify

Requires Open Watcom 2.0 (default `E:\WATCOM`), Python 3, and 32-bit MinGW GCC for host tests.

```powershell
pwsh -File win\build.ps1
python win\tests\check_binaries.py build\win
gcc -O2 -Wall -Wextra -Werror -o build\test_win_core.exe win\tests\test_win_core.c win\common\snd2lpt_core.c
gcc -O2 -Wall -Wextra -Werror -o build\test_win_vxd.exe win\tests\test_win_vxd.c win\common\snd2lpt_core.c
build\test_win_core.exe
build\test_win_vxd.exe
```
