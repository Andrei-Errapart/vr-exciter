# HDD spindle driver board

A carrier PCB that screws to the underside of the gutted 3.5" hard drive. It
drives the spindle motor through the drive's own **spring contacts**, so the
magnet disc in `../disk/` can spin at 3000 rpm.

- **MCU:** WeAct Studio STM32G474CEU6 **Core Board** (the square 36 × 28 mm
  board), on sockets.
- **Motor driver:** SimpleFOC Mini v1.0 (TI DRV8313), on sockets, driven in
  3-PWM mode from TIM1.
- **Motor supply:** external 12 V on a screw terminal, or USB through an
  MT3608 boost module (5 V → 12 V). Jumper JP1 selects between them.
- **Supply monitor:** VM ÷ 11 into an ADC pin.
- **Current sensing:** VM bus current (INA181) and inline phase A/B current
  (two INA240), all into ADC pins.
- **Speed/angle pickup:** input for a VR (variable reluctance) pickup coil
  under the magnet disc, into a comparator and ADC pin.

KiCad 10 project: `hdd-driver.kicad_pro`. The schematic passes ERC with 0
violations. The PCB is fully routed: DRC reports 0 unconnected items. The
remaining DRC errors are the C2/U2 courtyard overlap and U3 in the edge
keepout, plus silkscreen warnings.

![PCB layout on the drive](doc/layout-on-hdd-underside.jpg)

## Files

| Path | Content |
|------|---------|
| `hdd-driver.kicad_sch`, `.kicad_pcb`, `.kicad_pro` | Schematic and PCB. They were generated once by script and are now the source: edit them in KiCad. |
| `sym-lib-table`, `fp-lib-table` | Project libraries `hdd-driver` (paths use `${KIPRJMOD}`) |
| `lib/hdd-driver.kicad_sym` | Symbols: `WeAct_STM32G474_CoreBoard`, `SimpleFOC_Mini_v1.0`, `MT3608_Boost_Module`, `HDD_Motor_SpringContacts` |
| `lib/hdd-driver.pretty/` | Footprints for those parts, plus `MountingHole_2.4mm_M2_Pad` and `MountingHole_3.2mm_M3_Pad` |
| `lib/3d/*.step` | Module models (WeAct, SimpleFOC Mini, MT3608) with pins-down headers |
| `lib/3d/src/` | WeAct's original STEP, the same STEP with its headers stripped, and the KiCad source boards the module models are exported from |
| `Export_HddDriver_V1_zip` | JLCPCB manufacturing package; see [Regenerating generated files](#regenerating-generated-files) |
| `scripts/export-test-model` | Fit-test 3D models; see [Checking the fit](#checking-the-fit) |
| `scripts/module-models/` | Regenerates `lib/3d/*.step` (`make-module-models`) |
| `scripts/library/` | Generators that made the symbols and footprints, plus a small S-expression helper. Rerunning them overwrites edits made in KiCad. |
| `scripts/photo/rectify_underside.py` | The photo measurement behind the board geometry |
| `doc/` | Images: candidate holes, outline options, final layout on the photo |

## Mechanics

### Drive frame

All drive positions are in a **drive frame**: a bottom view as photographed,
with the connector end at the top.

- **X** runs to the right from the drive's centre line.
- **Y** runs down from the connector end.
- The PCB's aux and grid origins sit at the drive-frame origin, which is
  KiCad position (150, 40) mm. Set the KiCad coordinate display to the grid
  origin and positions read directly in this frame.

The positions come from `../disk/hdd-photos/07-hdd-underside-width-ruler.jpg`.
That photo is taken at an angle, and its rulers lie about 26 mm below the
underside of the drive, so ruler scale is no use here (on the rectified image
the rulers read about 2 % short). Instead, the photo was rectified with a
homography fitted to the four **SFF-8301 bottom mounting holes**. Those holes
are 95.25 mm apart across the drive, 41.28 mm from the connector end, with
the second pair 44.45 mm further down. Expect about ±0.5 mm on the features
below. `scripts/photo/rectify_underside.py` has the method and the pixel
data.

| Feature | X | Y | Notes |
|---|---|---|---|
| Screw hole 2 | 16.69 | 15.29 | M2, holds the PCB |
| Screw hole 3 | 16.73 | 31.27 | M2, holds the PCB |
| Screw hole 7 | −9.05 | 56.92 | M2, holds the PCB **and** the spring-contact block |
| Screw hole 8 | 31.29 | 62.90 | M2, holds the PCB |
| Screw holes 1, 6 | −43.37 / −42.58 | 17.63 / 63.39 | Not used: a plain rectangle cannot reach them without a notch around SFF hole 4 |
| SFF holes 4, 5, 9, 10 | ±47.625 | 41.28 / 85.73 | Drive mounting holes (6-32) on the side rails; outside the PCB |
| Spring contacts 1–3 (tips) | −11.83 / −9.83 / −7.87 | 63.67 / 63.17 / 62.60 | 2.0 mm pitch, about 6.0 mm from screw 7, strip turned 13.5° |
| Spindle axis | 0.2 | 95.9 | The large circle (R ≈ 20) |

`doc/hdd-underside-candidate-holes.jpg` shows the hole numbering.

### PCB

- **Outline:** a plain rectangle, X −36…38 and Y 0…73 (74 × 73 mm), 1.6 mm
  thick. It started as option B in `doc/outline-options.jpg` (Y 12…88). The
  first test print showed that the bottom edge sat on the motor, so the
  outline moved 15 mm towards the connector end. It now ends about 3 mm short
  of the motor circle. The top edge used to reach 3 mm past the drive's
  connector end; it was cut back to sit flush with it. The sides still clear
  the rail bulges around SFF holes 4 and 5.
- **Edge keepout:** component courtyards stay 1 mm clear of the board edge.
  The rule area `EdgeKeepout` (a 1 mm frame inside the outline) and the
  custom rule in `hdd-driver.kicad_dru` enforce this in DRC. Footprints
  excluded from the BOM (the mounting holes and other copper-only parts) are
  exempt.
- **GND pours:** `GND_TOP` on F.Cu and `GND_BOTTOM` on B.Cu cover the whole
  board (0.3 mm clearance, thermal reliefs). The rule area
  `J2_SpringKeepout` (J2's B.CrtYd) keeps the bottom pour and vias away from
  the spring pads. 0.6/0.3 mm GND stitching vias run about every 5 mm round
  the edge and on a 10 mm grid inside, only where both pours have copper.
- **Mounting:** four M2 screws in holes 2, 3, 7 and 8. Holes are 2.4 mm
  (ISO 273 medium fit), plated with a 4.2 mm pad, and tied to GND.
- **Corner holes H4–H7:** M3 (3.2 mm, plated, 6.4 mm pad, on GND), 4 mm in
  from each edge, at X −32 / 34 and Y 4 / 69. They are optional: for rubber
  feet, or for spacers to a housing. H6/H7 courtyards are kept free of parts
  on both sides. Since the top edge was cut back, H4 and H5 overlap the
  courtyards of U1 (WeAct) and U3 (MT3608); DRC reports this, and it is
  still open.
- **Spring contacts:** footprint `HDD_SpringContacts_3P_P2.0mm`, placed on
  screw 7 and rotated 13.5°. Three 1.4 × 4.0 mm pads on **B.Cu**, the side
  facing the drive. The pad centres lie within 0.2 mm of the measured spring
  tips. Order the board with ENIG (gold) finish for these pads.
- **Modules** on top, away from the drive:
  - WeAct board at the top left, with its USB-C facing the left edge.
  - MT3608 upright at the right, between holes 2/3 and the edge.
  - SimpleFOC Mini in the lower middle, between the MT3608 and hole 8,
    turned 180°.
  - JP1 between the WeAct board and holes 2/3; C1 and C2 next to the
    SimpleFOC `+` pad.
  - The 12 V screw terminal J1 at the lower left, wire entry facing out,
    with D1 beside it.
- **Stacking heights:**
  - 2×12, 2×5, 1×3 and 1×1 female sockets: 8.5 mm.
  - Male header plastic on the modules: 2.54 mm.
  - So each module PCB sits 11.04 mm above the carrier.
  - The MT3608 sits on its pins, 2.54 mm above the carrier.
  - The highest point is the WeAct board, about 16 mm above the carrier's
    top surface; the MT3608 trimmer reaches about 15 mm.
  - The drive needs feet at least that high when it stands on its underside.

## Electronics

```
J1 12V IN ─ D1 SS54 ─┬─ +12V ── JP1.1 ┐
 (reverse polarity)  │                ├─ JP1.2 = VM ─┬─ RS1 20 mΩ ─ VM_DRV ─┬─ SimpleFOC "+" ── DRV8313 VM
                     │   VBOOST ─ JP1.3 ┘            │  (U4 INA181: I_BUS)  └─ C1 470 µF + C2 100 nF
                     │      ▲                        └─ R1 100k / R2 10k ─ VM_SENSE ─ PA0
                     │   U3 MT3608 (set to 12 V)
                     │      ▲
                     └─ D2 B5819W ─ VCC_MCU ─ WeAct VCC (LDO input, 3.3–20 V)
                                    ▲
                     USB VBUS ─ WeAct's own B5819W ┘
```

- **JP1 1-2:** the motor runs from the external 12 V. D2 also feeds the WeAct
  `VCC`, so the MCU runs without USB. WeAct's own VBUS diode keeps the 12 V
  away from the USB host.
- **JP1 2-3:** the motor runs from USB. WeAct `VCC` (VBUS minus a Schottky
  drop, about 4.6 V) feeds the MT3608, and its 12 V output becomes VM. **Set
  the trimmer to 12 V before fitting the jumper.** The DRV8313 needs
  VM ≥ 8 V (UVLO), so USB 5 V can't drive it directly. USB current (and the
  1 A WeAct diode) limit the motor power in this mode.

| Signal | MCU pin (WeAct header) | SimpleFOC Mini | Notes |
|---|---|---|---|
| DRV_IN1 | PA8, TIM1_CH1 AF6 (P1.10) | IN1 (H1 pin 3) | |
| DRV_IN2 | PA9, TIM1_CH2 AF6 (P1.11) | IN2 (5) | |
| DRV_IN3 | PA10, TIM1_CH3 AF6 (P1.12) | IN3 (7) | |
| DRV_EN | PB12 (P1.5) | EN (9) | 10 kΩ into EN1–3, 100 kΩ pull-downs: the driver is off at reset |
| DRV_nFAULT | PB13 (P1.6) | nFT (10) | Open drain, 10 kΩ pull-up on the module |
| DRV_nSLEEP | PB14 (P1.7) | nSP (8) | |
| DRV_nRESET | PB15 (P1.8) | nRT (6) | |
| VM_SENSE | PA0, ADC1_IN1 (P2.20) | — | VM / 11; 35 V gives 3.18 V |
| PH_A/B/C | — | M1/M2/M3 | To the spring pads, A and B through RS2/RS3. Phase order only sets the direction of rotation. |
| I_A | PA2, ADC1_IN3 (P2.18) | — | Phase A current (U5 INA240A1, RS2 20 mΩ): 1.65 V − 0.4 V/A (inverted, see below), ±4 A |
| I_B | PA4, ADC2_IN17 (P2.16) | — | Phase B current (U6, RS3): same scale. On ADC2, so it can be sampled together with I_A in dual mode. |
| I_BUS | PA3, ADC1_IN4 (P2.15) | — | VM bus current (U4 INA181A2, RS1 20 mΩ): 1 V/A, 0–3.3 A, after C1/C2 so it is averaged |
| VR_IN | PA1, COMP1_INP / ADC12_IN2 (P2.17) | — | VR pickup coil on J3, biased to 1.65 V, 22 kΩ + BAV99 clamp, 470 pF |
| OPR | PB9, TIM4_CH4 AF2 (P1.24) | — | One pulse per revolution, 3.3 V push-pull (5 V tolerant: open drain to 5 V would also work). **Not on the PCB yet**: wire it to the header pin. Next to P1.23 = PB8/BOOT0: don't bridge them. |

- **SimpleFOC:** `BLDCDriver3PWM driver(PA8, PA9, PA10, PB12);`. The HDD
  motor has no sensors, so start with open-loop velocity control. Then:
  1. Close a speed loop on the VR pickup (60 pulses/rev). It also detects a
     stall.
  2. Use the VR pulses as a position sensor and run FOC in voltage mode.
     The VR coil gives no signal at standstill, so start open-loop and switch
     over once the pulses are steady.
- **Current sensing:** `InlineCurrentSense` with 0.02 Ω on PA2 and PA4
  (phase C unmeasured). Use gain **−20 for A** and +20 for B: U5's inputs are
  swapped for the layout, so I_A reads with the opposite sign. The INA240 rejects the PWM common-mode swing,
  so it can sample at any point of the PWM cycle. RS1/U4 measure the
  averaged supply current: use it for stall and overload detection.
- **VR input:** one coil end sits at `VR_BIAS` (1.65 V, R7/R8/C8), the other
  goes through R6 22 kΩ to `VR_IN`. The BAV99 clamps `VR_IN` to the rails;
  22 kΩ keeps the clamp current at about 2 mA even for a 50 V peak. Use COMP1
  (`VR_IN` on its INP pin, an internal DAC3 channel as threshold, hysteresis
  on) and route its output to a timer input capture. The same pin is on
  ADC12_IN2 for looking at the raw waveform.
- **Phase current:** an HDD spindle motor has only a few ohms per phase.
  Keep `voltage_limit` low, or the DRV8313 overcurrent protection
  (3 A min / 5 A typ) will trip.
- **Module 3V3:** the SimpleFOC Mini's `3V3` is the DRV8313's 10 mA
  regulator output. It is left unconnected.
- **More pin facts:** `../datasheets/weact_stm32G474/README.md` (WeAct board)
  and `../datasheets/drv8313/README.md` (SimpleFOC Mini).

## Firmware

`firmware/` is a PlatformIO project (Arduino-STM32 core + SimpleFOC 2.3.4;
2.4.0 does not compile against the installed core).

```sh
cd firmware
pio run                # build
pio run -t upload      # flash over USB DFU
host_test/run.sh       # vr_track's pulse handling on the PC, synthetic pulses (g++)
```

- **Console:** USB-C CDC serial, 115200. Commands are listed at the top of
  `src/main.cpp` (`E1` enable, `R<rpm>`, `V<volts>`, `A`, `F`, `I`, `J`, `P`,
  `S`, `T`, `L`, `D`, `K`, `B`, `W`, `Y` for the VR detectors, `C` for the closed
  loop, `O` for the OPR output). The driver is off after reset. SimpleFOC's `Commander` holds at most 20
  commands and does not check (a 21st broke `E` and `R` once); 18 are in use, so
  fold new settings into an existing letter, as `Y`, `C` and `O` do.
- **Version:** `fw_rev.py` stamps the build with `git describe --dirty` and the
  build time; the boot banner and `S` (`fw=`) print it, so every bench log names
  its firmware. Bench scripts and run records: `bench/` (index `bench/runs/runs.md`).
- **Flashing:** the first time, hold BOOT0 and tap NRST. Afterwards the `B`
  command reboots into the ROM DFU bootloader.
- **Spinning:** open-loop velocity, with a rotor alignment hold (`L`, 600 ms)
  and a ramp. Trips on phase/bus overcurrent (2.5 A), nFAULT and VM outside
  8.5-30 V.
- **PWM:** 25 kHz center-aligned on TIM1 (`PWM_HZ`). `platformio.ini` needs
  `lib_archive = no`: with an archive the linker picks SimpleFOC's weak generic
  `analogWrite` driver (1 kHz, 8 bit) and never links the STM32 one. The first
  bring-up runs were on that 1 kHz PWM; their conclusions (rotor swinging at low
  speed, 2 A current "peaks") were artifacts and are void. `S` prints `pwm_hz`.
- **Control loop:** the field angle (alignment, ramp, open-loop move) runs in a
  20 kHz TIM3 interrupt (12 us). `fast_adc.cpp` reads the ADCs by register in
  1.6 us (Arduino `analogRead` took 150 us); do not mix it with `analogRead`.
  `I_B` is ADC2's software-triggered injected group: ADC2's regular group
  belongs to the VR detector.
  `I<amps>` regulates the torque current Iq by adjusting the voltage (Vcap is the
  limit), `J<amps>` adds a start boost tapering to `I` at 60 rpm, `A`/`F` set the
  ramp below/above 60 rpm. `fieldrpm` (interrupt-counted field revolutions)
  checks the ramp; `vmmin` is the lowest VM during the run.
- **Measured (HDD motor, VM 11.5 V):** phase resistance about 1.75 Ω (DMM: 3.8 Ω
  between phases), inductance about 0.5 mH. The rotor needs about 1.0 A (not 0.5 A)
  to hold 60 rpm, and does not pull in from standstill with a fast ramp: `I1.0 J1.25
  A5 F10` starts reliably and reaches 400 rpm cleanly. Reaching 800 rpm worked
  electrically; the rotor pulsated a little. Wait until the disk has stopped
  before `E1` (a start against a coasting rotor tripped nFAULT once).
- **Pole pairs:** 4 (`POLE_PAIRS`), measured with the VR coil on 2026-11-15:
  with the earlier 6, B counted 1.5 times the commanded speed right after
  switch-off (450 pulses/s at `R300`). The speeds in the bullet above were
  commanded with 6, so the disc actually turned 1.5 times faster (600 and
  1200 rpm).
- **Start with the 60-magnet disc** (B's steel bar at 1 mm pulls the magnets):
  `I0.5` with a 20 rpm/s ramp stalled after the alignment snap;
  `L1000 I1.2 J1.3 V5 A5 F15` starts and reaches 300 rpm. `J1.5` tripped
  nFAULT once during the alignment (VM dipped to 10 V).
- **VR pickup (B):** with the real coil at 1 mm, about ±85 mV at 340 rpm and
  ±130 mV at 600 rpm (coasting), so it grows less than in proportion to the
  speed; one cycle per magnet; `vrpm` = pulse rate / 60. While the motor is driven,
  the PWM switching puts short spikes on `VR_IN` (keep the coil lead short and
  twisted: a long untwisted one picked up far more). Two detectors run side by
  side; `S` shows the selected one as `vrpm`/`vpps`, and both as `apps` (ADC)
  and `cpps` (comparator). `YS1`/`YS0` selects (default ADC).
- **ADC detector (default, `vr_adc.h`):** ADC2's regular group samples `PA1`
  on TIM1's update, once per PWM period (25.007 kHz) at a turn of the
  center-aligned counter, half a period from any switching; DMA fills a
  circular buffer that the main loop works through, and a sample's time is
  its index over the sample rate (no interrupt: ADC1/ADC2 share one, and
  SimpleFOC's current-sense code owns its handler). Per sample: median of 3,
  then a low-pass whose time constant is kept at most a tenth of the pulse
  spacing (1/8 below about 300 rpm, 1/4 at 600, 1/2 at 900, none from about
  1500; `YA` sets the strongest), then peaks and troughs with a hysteresis of
  30 % of the recent peak-to-peak (`YP`), at least 10 mV (`YM`; the
  standstill noise is 6-7 mV peak-to-peak after the 1/8 filter). One pulse per
  magnet: the rising crossing of the midpoint between the last peak and
  trough, interpolated between samples. Measured while driven: about 0-1
  false pulses/s at standstill, within about ±1 % (1 s windows) from 45 rpm to
  900 rpm, from about 30 rpm within a few %; 599-600 pulses/s at a 600 rpm
  hold. A fixed 1/8 low-pass counted 590 at 600 rpm (it smoothed away the weak
  magnet below), which is why it adapts. At 3000 rpm the 25 kHz rate gives
  8.3 samples per pulse; if that proves too few, sampling at both counter
  turns (TIM1 RCR = 0) would give 50 kHz.
- **Comparator detector (fallback, `vr_capture.h`):** `PA1` -> COMP1
  (threshold DAC3 CH1, `YQ`, `YC` = idle level, hysteresis `YH`) -> TIM2 input
  capture 1, then TIM2's input filter (`YF`, default 15 = about 6 us) and an
  edge lockout (`YL`, 50 % of the shorter of the last two periods, at least
  100 us); `rej=` counts the locked-out edges. Before the filter the PWM
  spikes gave 6000-13000 false edges/s; with it, within about 5 % from
  130 rpm, none below 55 rpm (the pulses stay inside the hysteresis band), and
  it misses the weak magnet (59 per revolution). Each ADC sample kicks the
  22 kΩ node, so with the ADC detector running it also counts a few hundred
  false edges/s at standstill. Each comparator switch steps `VR_IN` by about
  30 mV in its own direction (τ ≈ 10 us, the 22 kΩ · 470 pF input), even with
  the driver off.
- **Odd magnet positions:** in every revolution (two `W60` bursts while
  coasting, before and after balancing the disc), one position gives no
  midpoint crossing in the raw signal (its pulse peaks about 90 mV lower than
  the others at 340 rpm), and the position 16 magnets earlier has a trough
  about 140 mV deeper. The magnets are printed in, so it is probably two
  magnets of different strength or depth. The ADC detector counts both; the
  comparator misses one.
- **VR scope (`W<us>`):** 4000 evenly spaced samples, `<us>` apart (default 5,
  at least 2), of `VR_IN`, `I_B` and the PWM pins PA8-PA10, printed as
  `vr ib pwm` lines between `scope begin ...` and `scope end`. TIM6 triggers
  ADC1 and ADC2 together; DMA stores them and copies `GPIOA->IDR` on the same
  tick, so the control interrupt cannot skew the timing. It works while the
  motor runs, but blocks the main loop (protection checks, current regulator)
  for the burst and its printout, and pauses the ADC detector (so do not use it
  in closed loop). The fast sampling loads the 22 kΩ input: `VR_IN` reads about
  37 mV low at 5 us and 89 mV low at 2 us, and the comparator sees the same
  shift, so the edge count during a burst is not representative.
- **Closed loop (`vr_track.h`, experimental):** the ADC detector runs in the
  20 kHz control interrupt and hands each pulse (time corrected for the filter
  delays, and its swing) to `vr_track`, which labels the magnets 0..59. `CL`
  learns, at a steady open-loop speed: each magnet's angle (from the intervals),
  a signature for the lock, and the electrical offset (the open-loop field + 90°:
  SimpleFOC applies the voltage 90° ahead of the angle it is given). `C1`
  applies the voltage on the q axis of the estimated rotor angle (last magnet's
  angle + speed x time, plus a 40 us actuation lead); a speed regulator on B
  sets it, 0..Vcap (no braking), with `I` as a current limit. `CT` trims the
  angle, `C0` returns to open loop. Measured (bench run
  `2026-11-15_1820_cl-step3_to-2430rpm`): at 600 rpm 0.3-0.9 V and up to 0.35 A
  instead of 2.1-2.5 V and 1.2 A in open loop; 1800 rpm at about 1.9 V, 0.5 A,
  1.4 W from the supply; within ±0.3 % to about 2100 rpm. The swing signature
  learned at 600 rpm made false lock corrections above about 1800 rpm, and from
  about 2250 rpm the voltage reached the VM/2 cap; the disc stalled near
  2420 rpm.

- **OPR output (`opr.h`, untested on hardware):** one pulse per revolution on PB9
  (P1.24) for an external device that synchronizes its sensor angles. It marks a
  fixed mechanical angle, `OA<deg>` past the index. The index is the weak magnet,
  which `CL` learning finds as the label with the smallest pulse swing relative to
  the median. It is a physical position, so a relearn finds the same magnet. The
  control interrupt predicts when the angle passes (last magnet's pulse + learned
  angle / speed). When that is under 100 us away, it starts TIM4 in one-pulse mode
  with the remaining delay, so the edge is not on the interrupt's 50 us grid. The CPU
  cycle counter is tied once to the ADC sample clock (both from SYSCLK, so no drift),
  and again after the `W` scope or an ADC overrun. No pulse unless the tracker is
  learned and locked, at 60 rpm or more; a prediction later than 5 us is skipped,
  not sent. `OW` sets the width (default 100 us), `OP` the polarity, `OE` on/off, `O`
  prints the state (index label, how often another label had the weakest swing,
  pulse / late / skipped counts, the last revolution time). After a reboot, learn
  again with `CL` (the tracker is not stored). Set `OA` against the external device:
  the learned index is wherever the weak magnet's pulse is detected, and the ADC
  latency and filter delays leave a constant offset of a few us.

## Checking the fit

```sh
scripts/export-test-model                  # -> build/test-model/
scripts/export-test-model --thickness 2.4  # stiffer print, same hole positions
```

This makes a copy of the PCB with the three spring pads replaced by
through-slots of the same size and angle, and exports:

- `test-board.stl` / `test-board.step`: the bare board with every hole, in
  drive-frame coordinates.
- `test-assembly.step`: the board with the module models.

To check:

1. Print `test-board.stl`.
2. Screw it on with the M2 screws in holes 2, 3, 7 and 8.
3. Look through the slots: each spring tip should sit in the middle of its
   slot, and the print should lie flat.

If something is off, move the parts in the PCB rather than in the scripts.
The spring pads belong to footprint J2; move or rotate J2 around screw 7.
The holes are H1, H2 and H3.

The first print (2026-10-25) confirmed the four M2 holes and the three
spring slots. The outline was then moved 15 mm away from the motor; see
[PCB](#pcb).

## Before ordering

- [x] Test print: M2 holes and spring slots fit (first print).
- [ ] Reprint after the outline move: the bottom edge clears the motor, and
      the top edge past the connector end touches nothing.
- [ ] **Bottom side faces the metal base.** Socket and terminal leads stick
      out about 1.5 mm, and the board sits flat against the bosses. Either
      cut the leads flush and insulate the bottom (Kapton), or check on the
      test print where the base is recessed. Raising the board on spacers
      would also lift it off the springs.
- [ ] MT3608 pad positions: modules differ between vendors. Measure yours
      against footprint `MT3608_Boost_Module` (VIN−/VIN+ 7.87 mm apart,
      31.2 mm between input and output pads).
- [ ] Route the board. Use wide traces (≥ 0.8 mm) for VM, GND and PH_A/B/C,
      and GND pours on both layers, kept clear of the spring pads.
- [ ] Confirm that the J1 screw terminal's wire entry faces the board edge in
      the 3D view. (J3, the VR coil terminal, faces the right edge.)
- [x] Route the current-sense and VR parts. The shunt areas are routed by hand
      and their tracks are **locked**. Each INA input runs on its own track to
      its shunt pad (Kelvin), so trace resistance doesn't add to the 20 mΩ.
      The rest was routed with KiCadRoutingTools (see [Routing](#routing)).
- [ ] VR pickup coil: check that its pole face is narrower than the magnet
      pitch (10 mm), with the long side radial.

## Routing

The board was routed in two steps:
1. **By hand** (locked tracks):
   - The three shunts with their Kelvin sense legs.
   - PH_A/PH_B from the SimpleFOC pads through RS2/RS3 to J2. They run on
     B.Cu below the spring pads and enter them from the lower end. The vias
     sit outside `J2_SpringKeepout`.
   - The VM/VM_DRV stubs at RS1.
2. **The rest** with
   [KiCadRoutingTools](https://github.com/drandyhaas/KiCadRoutingTools),
   using KiCad's bundled Python:

   ```sh
   python3 py_router/route.py hdd-driver.kicad_pcb routed.kicad_pcb \
     --nets /3V3 /I_A /I_B /I_BUS /VR_IN /VR_P /VR_BIAS GND \
     --track-width 0.3 --power-nets /3V3 --power-nets-widths 0.4 \
     --keep-input-copper --write-fill --same-net-pad-clearance 0.2 --fab-tier standard
   ```

   Run it on a copy. Afterwards:
   - Set its 0.45 mm vias to 0.5/0.3 mm (the project minimum).
   - Move any via off a pad.
   - Give GND pads with a one-spoke thermal a solid zone connection.
   - Copy the board back, but not the `.kicad_pro`: the router lowers
     `min_hole_clearance` to 0.2 mm in its copy.

   Don't autoroute the shunt nets (PH_A/B, PH_A/B_DRV, VM, VM_DRV). The
   router doesn't know about Kelvin connections, and in a trial it joined
   three of the six sense inputs onto the high-current path.

## Regenerating generated files

| What | Command | Needs |
|---|---|---|
| JLCPCB order package | `./Export_HddDriver_V1_zip` writes `HddDriver_V1_<date>.zip` (Gerbers, drills, JLCPCB BOM/CPL, PDFs, STEP, order notes). It runs ERC and DRC first and works on a copy of the board. | KiCad 10, python3, zip. LCSC part numbers are in the script. |
| Fit-test models | `scripts/export-test-model` | KiCad 10 (`kicad-cli` and its bundled Python) |
| Module STEP models | `scripts/module-models/make-module-models` | KiCad 10. Add `--strip` with `OCP_PYTHON=<python with cadquery-ocp>` to redo the WeAct header stripping. |
| Symbols / footprints | `python3 scripts/library/gen_symbols.py`, KiCad Python `scripts/library/gen_footprints.py` | Overwrites lib edits |
| Photo measurement | `python3 scripts/photo/rectify_underside.py PHOTO [OUT.png]` | opencv-python, numpy |

The schematic and PCB were made by one-off scripts that are not kept here.
Edit them in KiCad.

## Sources

- **SFF-8301 Rev 1.9** (3.5" form factor):
  https://members.snia.org/document/dl/25862
- **WeAct STM32G474 Core Board:**
  https://github.com/WeActStudio/WeActStudio.STM32G474CoreBoard, via
  `../datasheets/weact_stm32G474/`
- **SimpleFOC Mini v1.0:** https://github.com/simplefoc/SimpleFOCMini (tag
  `v1.0`), via `../datasheets/drv8313/`
- **MT3608 module drawing:**
  https://components101.com/modules/mt3608-2a-dc-dc-step-up-power-module
