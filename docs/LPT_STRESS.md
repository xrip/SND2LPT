# SND2LPT LPT load measurements

English · [Русский](LPT_STRESS.ru.md)

This document records synthetic LPT input sweeps for PY32 and CH32. For isolated synthesis costs, see [Performance](../README.md#performance).

## PY32F003F18P6TU input load

One chip ran the diagnostic firmware at approximately 48 MHz. The audio buffer held 128 frames.

The [recorded sweep](lpt-load.csv) contains 187 cases. It includes 14 runs without input and 14 bursts. Each sustained test ran for 200 ms.

The test counts each address and data pair as two events. Each MIDI byte counts as one event. The rates refer to input events per second.

The table shows the last rate that passed before the first failure. If every rate passed, the table shows the highest tested rate. The tests use synthetic patterns. Actual games and physical LPT ports can give different results.

| Mode and workload | Last rate before a failure | First failing rate tested | First failure |
| --- | ---: | ---: | --- |
| Covox | 100,000 bus changes | — | The 96 kHz sampler can miss writes |
| Stereo-On-1 | 100,000 | — | — |
| FTL | 100,000 | — | — |
| DSS | 7,000 | 10,000 | 585 writes while full |
| OPL2, nine FM channels, repeated pitch | 75,000 | 100,000 | 3,401 drops |
| OPL2, nine FM channels, alternating pitch | 30,000 | 40,000 | 1,325 drops |
| Tandy, four voices | 50,000 | — | The test counted all ACK pulses |
| CMS, twelve voices | 20,000 | 30,000 | 871 underruns |
| MIDI, 24 panned voices, repeated note | 30,000 | 40,000 | 2,025 drops |
| MIDI, 24 panned voices, alternating notes | 20,000 | 30,000 | 41 drops |
| SID, three voices and filter | 40,000 | 50,000 | 582 underruns |
| AY, one expanded chip | 50,000 | 75,000 | 1,427 underruns |
| AY, two expanded chips | 30,000 | 40,000 | 446 underruns |
| AY, two compatibility chips | 40,000 | 50,000 | 659 underruns |

With alternating OPL2 pitch, the receiver lost 1,325 commands at 40,000 events/s. The 50,000 events/s run passed. At 75,000 events/s, the receiver lost 786 commands. The data does not establish a single throughput limit.

Each synth profile passed a separate 128-event burst. The burst rate was 100,000 events/s except for Tandy at 50,000. DSS consumes 7,000 bytes/s. The generator ignored its full signal.

OPL2 profile 1 repeats `0xE8` at register `0xA8`. Profile 2 alternates `0xA8` and `0xE8`.

MIDI profile 1 repeats note 28. Profile 2 alternates notes 28 and 92. Both MIDI profiles use running status and velocity 92.

### AY and CMS comparison

| Workload | C cycles/frame | Thumb cycles/frame | Highest passing input rate, C → Thumb |
| --- | ---: | ---: | ---: |
| CMS, twelve voices | 620 | 507 | 10,000 → 20,000 |
| CMS, heavy envelope workload | 718 | 567 | — |
| AY, one expanded chip | 779 | 504 | 30,000 → 50,000 |
| AY, two compatibility chips | 994 | 653 | 10,000 → 40,000 |
| AY, two expanded chips | — | — | 3,125 → 30,000 |

### Repeat the PY32 test

**Disconnect the DB25 connector before the test.** The test drives the pins.

1. Install the [PY32 bench firmware](https://github.com/xrip/SND2LPT/tree/bench#uart-diagnostics).
2. Open the UART at 115200 baud with 8N1.
3. Send `H` to check the pins and timers.
4. Send `B` to measure synthesis alone.
5. Send `L` to start the load sweep.
6. Wait for `L complete`.

PA2 also carries D2, so OPL2 can cause a UART break.

TIM16 drives PA6. TIM14 drives PF0 where necessary. TIM17 triggers DMA writes to EXTI. Tandy uses a TIM14 compare event for ACK.

Compare scheduled events, interrupt entries and decoded words. Check dropped commands, mismatches and underruns separately. A lost word can shift the comparison phase. Interrupt counts alone do not establish correct playback.

Covox samples the bus directly. Stereo and FTL use interrupts without a synth FIFO. These tests do not check every DAC sample. They do not measure cable timing, external voltages or analog audio.

## CH32V003F4P6 input load

Each sweep used 200 ms windows on one CH32V003F4P6 at 48 MHz. SysTick generated the input pattern. Software requests triggered EXTI while the PWM interrupt and synthesis ran. These measurements do not establish a maximum rate for a DOS PC or a physical cable.

| Workload | Highest Passing Sustained Rate | Burst Test |
| :--- | :---: | :---: |
| **Stereo-On-1** (96 kHz) | `100,000` events/s | — |
| **DSS** (48 kHz ISR, 7 kHz FIFO) | `7,000` events/s (`585` writes to a full FIFO at `10,000` events/s) | — |
| **TNDLPT 4ch** (48 kHz) | `50,000` events/s (`10,000` ACKs) | `128` @ 50k: `0` drops, `0` underruns |
| **CMSLPT 12ch + env** (48 kHz) | `30,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **AY CSM 3ch expanded** (32 kHz) | `50,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **AY Dual 6ch compat** (32 kHz) | `40,000` events/s | `128` @ 100k: `0` drops, `0` underruns |
| **OPL2 9ch FM+fb, repeated pitch** (24 kHz) | `40,000` events/s | `64` @ 100k: `0` drops, `0` underruns |
| **OPL2 9ch FM+fb, alternating pitch** (24 kHz) | `30,000` events/s | `64` @ 100k: `0` drops, `0` underruns |
| **OPL2 6ch + rhythm, alternating pitch** (24 kHz) | `40,000` events/s (`50k`: `0` underruns, `157` drops) | `64` @ 100k: `0` drops, `0` underruns |
| **MIDI S2P 16v (12m + 4d, panned)** (24 kHz) | `10,000` bytes/s (3.2x MIDI baud) | `64` @ 100k (24v): `0` drops, `0` underruns |
