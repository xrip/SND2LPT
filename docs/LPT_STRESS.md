# LPT load test on PY32F003F18P6TU

## Result

These measurements predate the MT-32 mapping and the removal of the release interrupt counters. The test device ran at approximately 48 MHz. All ten modes passed the no-input run with audio enabled. The first limit was usually the audio producer or command queue. The test counted every scheduled EXTI request, even during overload. An interrupt count alone cannot establish reliable playback.

Two sweeps produced the same pass and fail results. Each sweep ran 187 cases, including 14 no-input baselines and 14 short bursts. The [recorded data](lpt-load.csv) contains one sweep. Rates below are input events per second over a 200 ms window. Each address and data pair costs two events. These results apply only to the tested patterns and build.

| Mode and workload | Highest passing rate tested | First failing rate tested | First failure |
| --- | ---: | ---: | --- |
| Covox | 100,000 bus changes | — | Direct 96 kHz sampling. No per-write capture guarantee |
| Stereo-On-1 | 100,000 | — | — |
| FTL | 100,000 | — | — |
| DSS | 7,000 | 10,000 | 585 writes while full |
| OPL2, nine FM channels, repeated pitch | 40,000 | 50,000 | 2,135 drops |
| OPL2, nine FM channels, alternating pitch | 30,000 | 40,000 | 1,389 drops |
| Tandy, four voices | 50,000 | — | All ACK completions counted |
| CMS, twelve voices | 20,000 | 30,000 | 889 underruns |
| MIDI, 24 panned voices, repeated note | 30,000 | 40,000 | 2,078 drops |
| MIDI, 24 panned voices, alternating notes | 20,000 | 30,000 | 105 drops |
| SID, three voices and filter | 30,000 | 40,000 | 619 underruns |
| AY, one expanded chip | 40,000 | 50,000 | 134 underruns |
| AY, two expanded chips | 15,000 | 20,000 | 25 underruns |
| AY, two compatibility chips | 20,000 | 30,000 | 196 underruns |

Every synth profile handled a separate 128-event burst without a command mismatch, FIFO drop or underrun. The burst rate was 100,000 events/s for all synths except Tandy, which used 50,000. DSS consumes 7,000 bytes/s. The generator deliberately ignored its full signal.

## OPL2 and MIDI

The test includes both repeated and changing values. For OPL2, profile 1 repeatedly writes 0xE8 to register 0xA8. Profile 2 alternates 0xA8 and 0xE8 at that register. For MIDI, profile 1 repeats note 28 and profile 2 alternates notes 28 and 92. Both use running status and velocity 92. These are synthetic workloads.

OPL2 now refreshes only the pitch-dependent values that changed. In an isolated SRAM test, a repeated low-byte write fell from 530 to 152 cycles. A sweep over the low byte fell from 530 to 210 cycles on average. A block and upper-bit sweep fell from 572 to 343 cycles. These measurements exclude rendering. The nine-channel renderer still takes 852 cycles/frame.

The Thumb-1 MIDI mixer advances phase and gain in registers. It preserves the two fixed-point shifts for panning. With all 24 slots occupied, one scan finds a matching key or the voice to replace. Each entry combines the voice priority, velocity, slot index and key. The slot index preserves the original tie order. The 96-byte table fits inside the existing synth union.

The first implementation passed 20,000 alternating events/s but dropped 93 commands at 30,000 repeated events/s. Keeping the dispatcher off the incomplete-message path and inlining rank updates recovered the repeated-note result. The final build raised the alternating-note pass point from 15,000 to 20,000 events/s. At 30,000 alternating events/s the input queue lost 105 of 6,000 commands even though the audio buffer never ran dry.

## AY and CMS kernel comparison

The same chip and input patterns produced the following results before and after the assembly changes. TIM14 measured isolated synthesis costs. The load sweep ran separately with input handling and audio interrupts enabled.

| Workload | C cycles/frame | Thumb cycles/frame | Highest passing input rate, C → Thumb |
| --- | ---: | ---: | ---: |
| CMS, twelve voices | 620 | 507 | 10,000 → 20,000 |
| CMS, heavy envelope workload | 718 | 567 | — |
| AY, one expanded chip | 779 | 643 | 30,000 → 40,000 |
| AY, two compatibility chips | 994 | 849 | 10,000 → 20,000 |
| AY, two expanded chips | — | — | 3,125 → 15,000 |

AY caches each channel’s waveform, short-period reciprocal and fixed stereo contribution when the corresponding registers change. Envelope levels still advance on every frame. In a separate SRAM test with six fixed-volume channels, all gates open and period 2, the dual expanded average fell from 1,071 to 868 cycles/frame.

The isolated benchmark and load sweep use different register sequences. Dual expanded AY remains the limiting case. Its pass point rose from 10,000 to 15,000 events/s in this pass. At 20,000 events/s all 4,000 interrupts reached the decoder, but the audio buffer ran empty 25 times. The isolated dual compatibility benchmark rose slightly from 847 to 849 cycles/frame. Its passing input rate stayed at 20,000 events/s.

Run `python3 tests/arm_kernels.py` from the repository root on Linux or WSL with Arm GNU tools and Unicorn 2.1.4. This test compiles the C reference and Thumb functions into the same test image. It checks one million frames per engine. AY and CMS compare each frame. MIDI and OPL2 compare each 16-frame block. The OPL2 test also compares state after every register write. It does not access a serial port.

## How to repeat

Follow the [diagnostic build instructions](https://github.com/xrip/py32vox/tree/bench#uart-diagnostics) on the `bench` branch. The current build differs from the image that produced the CSV. Disconnect the LPT host and leave the UART adapter connected. The test drives pins. Do not connect a second output driver. Open the UART at 115200 8N1. Send H to check pins and interrupt rates, B for isolated workloads and L for the load sweep. Do not send other commands during the sweep. A terminal can see a break during OPL2 tests because PA2 doubles as D2. Wait for L complete.

TIM16 drives D6 on PA6. TIM14 alternates the address flag on PF0 where needed. TIM17 triggers DMA writes to EXTI SWIER while the CPU runs the IRQ handlers, command decoder, synthesizers and audio producer. Tandy uses TIM14 compare for ACK. Diagnostic counters add work. The input sequence repeats a two- or four-event pattern. Writes to different registers and different sound programs can have different costs.

For a synthesizer, check that scheduled requests, EXTI entries and decoded words agree. Check dropped, mismatch and underrun separately. An alternating-byte mismatch after a dropped word can persist because the comparison loses its phase. The counts are deltas within each test, including queue recovery for underruns. The H command also prints cumulative counters, which include time spent printing diagnostics over UART.

Covox reads the data bus directly. Stereo and FTL exercise the interrupt path without a synth FIFO. These tests do not compare every DAC output sample. The main sweep injects interrupts internally. A separate SRAM test generated real PB7 transitions using TIM17, with PF0 and PA6 supplied by TIM14 and TIM16. Neither setup verifies the external LPT voltage levels, cable, DOS host timing, or analog output. Test those on the assembled board.

## Build and verification

- GCC 15.2.1, Cortex-M0+, Thumb, -O2. The release and instrumented bench builds differ. The benchmark UART shares pins with the data bus.
- The original 55,416-byte test image SHA-256 after padding with erased bytes to 64 KiB was 412679a8b6ee7f6dde5f13bfdb05a83012bba17aa5e9821d38682c09a984ef0f.
- We read the original 64 KiB image twice before the test. After the test, we restored it and checked every byte.
- The following hardware check passed on the diagnostic build. PF0 and PF1 rising edges, PA7 and PB7 routing, DSS full, PA12 and TIM1 repetition counters 0 through 3. PA2 and PA3 were in UART use.
- The host AY regression test runs with `cc -O2 -std=c11 tests/ay_synth_test.c -o aytest && ./aytest`. A separate comparison against the previous implementation matched both channels and internal state for one million frames.
