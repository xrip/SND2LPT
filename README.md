# SND2LPT diagnostics

Use [main](https://github.com/xrip/SND2LPT/tree/main) for board assembly, release firmware and DOS software. This branch adds two PY32 tests. The SRAM probe leaves flash unchanged. The [diagnostic firmware](#uart-diagnostics) replaces the application.

## UART echo test in SRAM

**Disconnect the DB25 for the entire test.** Use the [echo firmware from main](https://github.com/xrip/SND2LPT/tree/main/dos#check-the-connection). The separate `bench` firmware below uses a different test console.

The probe calls functions in the release image on the chip. It needs the matching `SND2LPT.elf` and `SND2LPT.bin` from the same build. The script checks both files against flash before it loads the probe into SRAM. Flash stays unchanged.

### Start the probe

1. Install Python, pyserial and Arm GNU tools.
2. Connect the [UART adapter](https://github.com/xrip/SND2LPT#install-py32-firmware). Use J2 for power. Leave the adapter power lead open.
3. Link J4 pin 6 to pin 3. Apply power. Disconnect the link after reset.
4. Open the `bench` worktree. Replace the release directory and COM port in the command below.
5. Run the first command once. Use the second command for each additional test.

```sh
python tools/uart_echo.py ../main/build/release COM4 --boot
python tools/uart_echo.py ../main/build/release COM4
```

The probe stays in SRAM until reset or power loss. It uses TIM3 to change the weak input pulls and read the ACK and BUSY pads. The first sweep tries the normal command. If the input pattern differs from `0x5EB`, the probe calls the echo function directly. The second sweep requests a UART break to drive D3 low.

| Result | Meaning |
| --- | --- |
| `PASS` | Both status pads returned all 48 samples. The inputs matched the requested levels. |
| `PARTIAL` | Both pads returned all 48 samples. The UART pins or the command pattern prevented a complete test. |
| `FAIL` | Check the reported input, return path or bridge. |

### Check for a bridge between D0 and D7

1. Keep the DB25 disconnected. Start the probe without a jumper.
2. Check the counts for both directions.
3. Only while the SRAM probe runs, connect PA0 (U1 pin 19) to PA7 (U1 pin 6).
4. Repeat the second command. Check for `BRIDGE`.
5. Disconnect the jumper. Repeat the second command.
6. Reset with BOOT0 low to start the release firmware. Disconnect the UART adapter before you connect the LPT host.

Both pins stay in input mode. The probe checks whether each pin follows the other in 16 trials per direction.

| Test on one PY32 at 48 MHz | D0 to D7 | D7 to D0 | ACK and BUSY, each |
| --- | ---: | ---: | ---: |
| Open pins | 0/16 | 0/16 | 48/48 |
| Jumper between PA0 and PA7 | 16/16 | 16/16 | 48/48 |
| Open pins after the test | 0/16 | 0/16 | 48/48 |

D2 and D3 stayed high with the UART adapter connected. The chip read `0x5EF` instead of `0x5EB`. The probe called the echo function directly. The open-pin runs gave `PARTIAL`. The jumper caused the expected `FAIL`.

The test cannot check external wiring, the status resistors, DOS timing or analog sound. Use the [DOS cable test](https://github.com/xrip/SND2LPT/tree/main/dos#check-the-connection) for the physical connection.

## UART diagnostics

Keep the DB25 disconnected. This firmware uses PA2 and PA3 for UART and drives test pins. Build and flash it with the following commands after you enter the bootloader.

```bash
cmake --preset bench
cmake --build --preset bench
python tools/py32_flash.py COM4 build/bench/SND2LPT.bin
```

See [docs/LPT_STRESS.md](docs/LPT_STRESS.md) for the recorded load tests and limits.

At 115200 8N1, send `H` for pin and timer checks, `B` for isolated synthesis costs, or `L` for the timed LPT load sweep. The sweep combines timer-driven data on PA6 with DMA requests to EXTI. It exercises the firmware without a DOS host. It cannot check cable timing or input voltage margins. The OPL2 test temporarily drives UART TX low, so a terminal may receive a break.

For each 200 ms run, compare `sent` with `edges` and check `dropped`, `mismatch` and `underrun`. A count of 128 requests identifies a burst. Covox samples the bus directly without EXTI. DSS reports writes attempted while full in `DSSfull`. The generator ignores flow control. For OPL2 and MIDI, profile 1 repeats a value. Profile 2 alternates pitches or notes. AY profiles 1, 2 and 3 exercise single expanded, dual expanded and dual compatibility mode, respectively.
