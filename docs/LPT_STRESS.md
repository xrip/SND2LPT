# SND2LPT measurements on PY32F003F18P6TU

These results came from a diagnostic build on one chip at approximately 48 MHz. The audio buffer held 128 frames. For CH32 results, see the [CH32 measurements](../ch32/README.md#measurements).

## Input load

The [recorded sweep](lpt-load.csv) contains 187 cases. It includes 14 runs without input and 14 bursts. Each sustained test ran for 200 ms. One address and data pair uses two events. A MIDI event here is one byte. Rates refer to input events per second.

The table shows the last passing rate before the first failure. If every rate passed, the table shows the highest rate tested. The tests use synthetic patterns. Actual games and physical LPT ports can give different results.

| Mode and workload | Highest rate in initial passing range | First failing rate tested | First failure |
| --- | ---: | ---: | --- |
| Covox | 100,000 bus changes | — | Direct 96 kHz sampling. No per-write capture guarantee |
| Stereo-On-1 | 100,000 | — | — |
| FTL | 100,000 | — | — |
| DSS | 7,000 | 10,000 | 585 writes while full |
| OPL2, nine FM channels, repeated pitch | 75,000 | 100,000 | 3,401 drops |
| OPL2, nine FM channels, alternating pitch | 30,000 | 40,000 | 1,325 drops |
| Tandy, four voices | 50,000 | — | All ACK completions counted |
| CMS, twelve voices | 20,000 | 30,000 | 871 underruns |
| MIDI, 24 panned voices, repeated note | 30,000 | 40,000 | 2,025 drops |
| MIDI, 24 panned voices, alternating notes | 20,000 | 30,000 | 41 drops |
| SID, three voices and filter | 40,000 | 50,000 | 582 underruns |
| AY, one expanded chip | 50,000 | 75,000 | 1,427 underruns |
| AY, two expanded chips | 30,000 | 40,000 | 446 underruns |
| AY, two compatibility chips | 40,000 | 50,000 | 659 underruns |

For alternating OPL2 pitch, 40,000 events/s lost 1,325 commands. The 50,000 events/s run passed. At 75,000 events/s, 786 commands dropped. The data does not establish a single throughput limit.

Each synth profile passed a separate 128-event burst. The burst rate was 100,000 events/s except for Tandy at 50,000. DSS consumes 7,000 bytes/s. The generator ignored its full signal.

OPL2 profile 1 repeats 0xE8 at register 0xA8. Profile 2 alternates 0xA8 and 0xE8. MIDI profile 1 repeats note 28. Profile 2 alternates notes 28 and 92. Both use running status and velocity 92.

## Isolated synthesis cost

TIM14 measured synthesis without LPT input, command decoding or PWM interrupt overhead. The maximum rate assumes that the CPU only renders audio.

| Synth Workload | Cycles / Sample | Max Rate | CPU Load (Native Rate) |
| :--- | :---: | :---: | :---: |
| **TNDLPT** (4 voices + noise) | `195` | `246.1 kHz` | `19%` @ 48 kHz |
| **TNDLPT max** (div=1 DAC + ch2 noise) | `260` | `184.6 kHz` | `26%` @ 48 kHz |
| **CMSLPT** (12 voices + 2 noise + envelopes) | `507` | `94.6 kHz` | `50%` @ 48 kHz |
| **CMSLPT max** (12 tone+noise + max 3-bit env) | `567` | `84.6 kHz` | `56%` @ 48 kHz |
| **OPL2** (0 / 1 / 4 active FM channels) | `33` / `141` / `404` | `1454` / `340` / `118 kHz` | `2%` / `9%` / `26%` @ 32 kHz |
| **OPL2** (all 9 active FM channels) | `843` | `56.9 kHz` | **`56%`** @ 32 kHz |
| **S2P MIDI** (8 / 16 melodic voices) | `294` / `537` | `163.2` / `89.3 kHz` | `14%` / `26%` @ 24 kHz |
| **S2P MIDI** (16 melodic + 4 drums) | `1,016` | `47.2 kHz` | **`50%`** @ 24 kHz |
| **S2P MIDI** (all 24 melodic / 24 panned) | `779` / `978` | `61.6` / `49.0 kHz` | `38%` / `48%` @ 24 kHz |
| **Sound Master AY8930** (compat / expanded) | `400` / `504` | `120.0` / `95.2 kHz` | `26%` / `33%` @ 32 kHz |
| **Dual AY8930** (all 6 voices + noise + env) | `653` | `73.5 kHz` | **`43%`** @ 32 kHz |
| **SSI-2001 SID** (3 voices, sync + ring + noise) | `758` | `63.3 kHz` | `50%` @ 32 kHz |
| **SSI-2001 SID** (3 voices + 2x 6581 SVF `Q=15`) | `857` | `56.0 kHz` | **`57%`** @ 32 kHz |

### AY and CMS comparison

| Workload | C cycles/frame | Thumb cycles/frame | Highest passing input rate, C → Thumb |
| --- | ---: | ---: | ---: |
| CMS, twelve voices | 620 | 507 | 10,000 → 20,000 |
| CMS, heavy envelope workload | 718 | 567 | — |
| AY, one expanded chip | 779 | 504 | 30,000 → 50,000 |
| AY, two compatibility chips | 994 | 653 | 10,000 → 40,000 |
| AY, two expanded chips | — | — | 3,125 → 30,000 |

## Repeat the test

1. Use the [PY32 bench firmware](https://github.com/xrip/SND2LPT/tree/bench#uart-diagnostics). Disconnect the DB25. The test drives pins.
2. Open the UART at 115200 8N1.
3. Send `H` for pin and timer checks. Send `B` for isolated synthesis costs.
4. Send `L` for the load sweep. Wait for `L complete`. PA2 also carries D2, so OPL2 can cause a UART break.

TIM16 drives PA6. TIM14 drives PF0 where necessary. TIM17 triggers DMA writes to EXTI. Tandy uses a TIM14 compare event for ACK.

Compare scheduled events, interrupt entries and decoded words. Check dropped commands, mismatches and underruns separately. A lost word can shift the comparison phase. Interrupt counts alone do not establish correct playback.

Covox samples the bus directly. Stereo and FTL use interrupts without a synth FIFO. These tests do not check every DAC sample, cable timing, external voltage levels or analog audio.
