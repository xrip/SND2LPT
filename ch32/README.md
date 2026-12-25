# SND2LPT for CH32V003F4P6

The CH32 has 16 KiB of application flash and 2 KiB of SRAM. Choose one [application edition](../README.md#sound-modes). All three editions support the four DAC modes. None includes SID.

## Initial programming with WCH-LinkE

Follow [Install CH32 firmware](../README.md#install-ch32-firmware) for the files, J4 connections and application commands. You can change editions at any time with WCH-LinkE. Each application starts at `0x08000000`.

## Optional VOXF loader

Install this loader only if you want to update the application from DOS. **This procedure replaces the factory loader** in the [1,920-byte boot region](https://github.com/cnlohr/ch32fun/blob/master/minichlink/chips.c#L2-L19) at `0x1FFFF000`.

Keep the DB25 disconnected and WCH-LinkE connected. Use the same terminal and directory as for the application. Stop if any command fails.

1. Download [CH32BOOT.BIN](https://github.com/xrip/SND2LPT/releases/download/SND2LPT/CH32BOOT.BIN) separately. Put it next to the application files.
2. Back up the original loader. Use a new filename if `original-boot.bin` already exists.

```sh
minichlink -r original-boot.bin bootloader 1920
```

3. Check that the backup contains exactly 1,920 bytes. Save a copy in a separate location.
4. Write VOXF to the boot region. Use the [minichlink](https://github.com/cnlohr/ch32fun/tree/master/minichlink) destination `bootloader` for this file.

```sh
minichlink -w CH32BOOT.BIN bootloader
```

5. Read back the number of bytes in `CH32BOOT.BIN`. Compare the two files. In Windows Command Prompt, run these commands.

```bat
for %I in (CH32BOOT.BIN) do minichlink -r check-boot.bin bootloader %~zI
fc.exe /b CH32BOOT.BIN check-boot.bin
```

6. If the files match, return to [step 7](../README.md#install-ch32-firmware). Write one application to `flash`. The loader alone cannot play sound.

## Updates and recovery

Use [SND2LPT FLASH](../README.md#update-firmware-from-dos) to change editions without a programmer. The running application starts VOXF. If the application cannot start the loader, use WCH-LinkE to write the application again.

VOXF checks PA2 at startup. A link from J4 pin 6 to pin 4 keeps VOXF active **only if it starts**. This link cannot start the loader. Leave pin 6 open for normal use.

## Wiring and checks

Use the [pin map](../docs/pinout.svg) and the [WCH package drawing](https://akizukidenshi.com/goodsaffix/CH32V003.pdf#page=12). VSS is pin 7, STROBE is pin 8 and VDD is pin 9. Data bits D0 through D7 use pins 10 through 17.

CH32 uses ACK on PA1. It does not drive BUSY or PE. Select Stereo-On-1 and FTL manually. Use `SND2LPT PINS` with a meter. Follow the DB25 numbers and the CH32 pin map. The GPIO labels on the DOS screen apply to PY32. Full `DIAG` echo requires PY32 firmware.

## Measurements

The following results came from a CH32V003F4P6 test device at 48 MHz with one flash wait state. The build used GCC 15.2.0 at `-O2`. The maximum rate is a calculation from the isolated synthesis cost. The load estimate includes approximately 85 cycles per PWM interrupt.

| Workload | Native Rate (Budget) | Measured Cycles/Sample | Max Rate | Total Load (Synth + PWM ISR) |
| :--- | :---: | :---: | :---: | :---: |
| **TNDLPT 4ch / max** | 48 kHz (`1,000` c) | `109.4` / `138.0` | `438.8` / `347.8 kHz` | `19.4%` / `22.3%` |
| **CMSLPT 12ch + env / max (oct=7)** | 48 kHz (`1,000` c) | `569.3` / `755.8` | `84.3` / `63.5 kHz` | `65.4%` / `84.1%` |
| **AY CSM 3ch / Dual 6ch (compat)** | 32 kHz (`1,500` c) | `458.9` / `797.4` | `104.6` / `60.2 kHz` | `36.3%` / `58.8%` |
| **AY CSM 3ch / Dual 6ch (expanded)** | 32 kHz (`1,500` c) | `734.7` / `1,336.9` | `65.3` / `35.9 kHz` | `54.7%` / `94.8%` |
| **OPL2 1ch / 4ch / 6ch FM** | 24 kHz (`2,000` c) | `151.7` / `483.0` / `703.9` | `316.4` / `99.4` / `68.2 kHz` | `11.8%` / `28.4%` / `39.4%` |
| **OPL2 9ch FM (no fb / fb=5, wf=2)** | 24 kHz (`2,000` c) | `1,035.1` / `1,300.7` | `46.4` / `36.9 kHz` | `56.0%` / `69.3%` |
| **OPL2 6ch + rhythm** | 24 kHz (`2,000` c) | `1,130.5` | `42.5 kHz` | `60.8%` |
| **MIDI 8ch / 16ch melodic (panned)** | 24 kHz (`2,000` c) | `570.8` / `1,089.0` | `84.1` / `44.1 kHz` | `32.3%` / `58.2%` |
| **MIDI 24ch melodic (center / panned)** | 24 kHz (`2,000` c) | `1,159.9` / `1,607.2` | `41.4` / `29.9 kHz` | `61.7%` / `84.1%` |
| **MIDI 12ch mel + 4 drums (16v panned)** | 24 kHz (`2,000` c) | `1,286.4` | `37.3 kHz` | `68.1%` |
| **MIDI 20ch mel + 4 drums (24v panned)** | 24 kHz (`2,000` c) | `1,812.3` | `26.5 kHz` | `94.4%` |

### LPT load on the test chip

Each sweep used 200 ms windows. SysTick generated the input pattern. Software requests triggered EXTI while the PWM interrupt and synthesis ran. These measurements do not establish a maximum rate for a DOS PC or a physical cable.

| Workload | Highest Passing Sustained Rate | Burst Test |
| :--- | :---: | :---: |
| **Stereo-On-1** (96 kHz) | `100,000` events/s | — |
| **DSS** (48 kHz ISR, 7 kHz FIFO) | `7,000` events/s (`10k` hits `585` full writes) | — |
| **TNDLPT 4ch** (48 kHz) | `50,000` events/s (`10,000` ACKs) | `128` @ 50k: `0` drops, `0` underruns |
| **CMSLPT 12ch + env** (48 kHz) | `30,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **AY CSM 3ch expanded** (32 kHz) | `50,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **AY Dual 6ch compat** (32 kHz) | `40,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **OPL2 9ch FM+fb, repeated pitch** (24 kHz) | `40,000` events/s | `64` @ 100k: `0` drops, `0` underruns |
| **OPL2 9ch FM+fb, alternating pitch** (24 kHz) | `30,000` events/s | `64` @ 100k: `0` drops, `0` underruns |
| **OPL2 6ch + rhythm, alternating pitch** (24 kHz) | `40,000` events/s (`50k`: `0` underruns, `157` drops) | `64` @ 100k: `0` drops, `0` underruns |
| **MIDI S2P 16v (12m + 4d, panned)** (24 kHz) | `10,000` bytes/s (3.2x MIDI baud) | `64` @ 100k (24v): `0` drops, `0` underruns |
