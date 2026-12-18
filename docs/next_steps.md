# Next steps: what to test, build and decide

Written 2026-12-18 at the end of the ARU vacation work. Read this
first if you are picking the project up. Priorities:

- **P0**: Do first.
- **P1**: needed before the board can be called working.
- **P2**: needed before the design is trusted in the chamber or handed on.


Verified so far, so you know where the edges are:

- Library `chamber_drivers` (CRC, TMP117, SHT4x, STC31) runs on the Nucleo
  bench project (STM32L476): ID reads, RH, temperature and CO2 readings work.
- The library compiles and links for the real target (STM32L412) in
  `measurement_plate_firmware`. **Nothing has run on the real board.**
- **STC31 CO2 accuracy has never been validated.** A breath test gave large
  negative readings (about -24,000 ppm) where a positive value was expected.
  Cause unknown. See section 1.2.

---

## Targets

- **CO2:** 5 % CO2 gas mix = 5 vol% = 50,000 ppm. The tolerance around it has
  not been stated yet (**ask supervisor**).
- **Temperature:** 37 C (body temperature). Each TMP117 must read within
  +/-0.1 C.

What follows from them (these change the plan, so read them):

**Temperature.** +/-0.1 C is the TMP117's own datasheet accuracy limit
(+/-0.1 C max over -20 to +50 C; verify in the datasheet), so there is no margin.
To tell pass from fail the reference must be much better than the sensor: aim
for 0.03 C uncertainty or better (calibrated reference probe in a stirred
bath or dry-block at 37 C). The TMP117 has a temperature offset register; a
one-point offset at 37 C is the normal way to bring a board inside +/-0.1 C
at the point that matters. Also expect the main sensor to read high from the
MCU and boost-converter heat; compare main against probe at 37 C.

**CO2.** From the STC31-C datasheet (Sensirion, v3.3; verify the figures
against the PDF):

- Achievable accuracy is +/-0.5 vol% (range 0.2 to 2.0 vol% depending on
  recalibration and conditions), base accuracy +/-0.2 vol% at the conditions
  where the forced recalibration (FRC) was done. At 5 vol% that is about
  +/-10 % of reading, so a reading anywhere in 4.5 to 5.5 vol% is within the
  datasheet's own claim.
- Temperature coefficient 0.02 vol% per C away from the FRC conditions, so
  37 C versus a 20 to 30 C calibration adds roughly 0.1 to 0.3 vol%.
- In the 0 to 100 vol% mode the output error from the compensation inputs is
  large: about 0.06 vol% per 0.1 C error in the temperature input and 0.04
  vol% per 1 % error in the RH input. In the 0 to 40 vol% mode the
  table gives much smaller values. This is the most likely reason for the
  breath-test failure (a few C of lag in the temperature input would give an
  error over 1 vol%, and the observed error was about -2.4 vol%). Still
  unproven.
- 5 vol% sits well inside the 0 to 40 vol% range, so evaluate the **0 to 40
  vol% mode** (0x0012 in N2, 0x0013 in air) instead of the 0 to 100 vol%
  mode (0x0011) used so far. Those two codes were transcribed from cut-off
  screenshots: re-check them in the datasheet first.
- A 5 % gas cylinder is available, so a real accuracy test and an FRC at the
  target concentration are possible. FRC is not implemented in the library
  yet.

**Probe waterproofing (hard requirement).** The probe board carrying the second
TMP117 dips into the culture medium in the well, so it MUST be waterproofed.
An unprotected probe board must never go into a well. 

---

### 1 STC31 CO2 validation on the Mikroe click (P0)

This is the largest technical risk. A thermal-conductivity sensor is very
sensitive to temperature, and the compensation input has not been shown to give
a correct elevated reading.

Known: single readings in room air scatter by about +/-1,000 ppm in standard
mode; averaging N readings improves roughly as 1/sqrt(N) at about 125 ms per
reading. The room-air mean varied from about 730 to 3,080 ppm across sessions.

Working hypothesis, **unproven**: the TMP117 sits outside the breath stream, its
reading lagged, and the temperature compensation was wrong during the breath
test. Do these in order:

- [ ] **The 5 % CO2 gas mix.** This is the only real accuracy test. Find
      out the balance gas (air-like or nitrogen: it decides the CO2-in-air or
      CO2-in-N2 mode) and note that cylinder gas is dry, so feed the RH input
      the true RH of the gas, not the room's.
- [ ] Test at the real chamber temperature, RH and CO2 range.
- [ ] Read datasheet section 3.3.8 (automatic self calibration). 
- [ ] Choose the measurement mode. 0x0011 (CO2 in air, 0-100 %) is verified
      against the datasheet. The others (0x0010, 0x0012, 0x0013 and the
      low-noise 0x0000-0x0003): **re-check them against the datasheet before using them**.
      For a 5 % target, repeat the tests in the 0-40 % mode and compare.
- [ ] Implement forced recalibration (FRC) at 5 % using the gas mix, and test
      whether it improves the reading at chamber temperature.
- [ ] **Ask supervisor:** the tolerance around the 5 % target, and the RH
      inside the 6- and 12-well imaging chambers (probably close to saturated
      at 37 C: confirm). Without the tolerance, "pass" has no meaning.

Pass: a documented test that shows the sensor reading the 5 % mix (50,000
ppm) to within the tolerance the supervisor gives, at 37 C and chamber RH.

---

## 2. When the boards arrive

### Stage A: bare-board checks (P1)

- [ ] Visual inspection, pin 1 of every IC against the datasheet.
- [ ] Resistance between each supply rail and ground before powering. No shorts.
- [ ] First power-up from a current-limited bench supply, **without** the coin
      cell. Check the 3.3 V rail and the boost converter output. Note the idle
      current.
- [ ] Connect SWD, confirm the MCU is detected.
- [ ] Load the real firmware project. **Check the I2C timing value equals
      0x00100D14** (the bench project used it at the same clock settings).
- [ ] UART output alive.
- [ ] I2C scan. Expect 0x48 (TMP117), 0x44 (SHT45). 0x29 (STC31) will not
      appear until it is soldered.
- [ ] LED polarity and behaviour.
- [ ] Early LSE crystal start-up test (the 32.768 kHz crystal must start
      reliably, including from a cold battery).

### Stage B: hand assembly (P1)

- [ ] **Solder the STC31-C.** Ordered seperately from DigiKey. Inspect, then run an I2C scan at once: 0x29 must
      acknowledge, and the product ID read must give `0x08010304` (the low
      byte is the revision and may change).
- [ ] **Solder the probe board's pads** to the main board (probe TMP117 at
      0x49). Confirm 0x49 appears in the scan **before** sealing anything.
- [ ] **Waterproof the probe** with the chosen method, then confirm 0x49 still
      acknowledges and the reading is sane. Do this before any accuracy test.
- [ ] **Coin cell.** Buy a CR1220. Fit a holder, or find or build a thin clip for the back of the
      PCB, since the board is only 20.5 mm across and has to fit in the chamber.
- [ ] **Real coin-cell sag test.** A coin cell has high internal resistance.
      Measure the supply voltage during the largest current pulses (STC31
      measurement, flash writes, boost start-up) and confirm the MCU does not
      brown out.

### Stage C: sensor verification against ground truth (P1)

None of this has been done. All sensors so far were only checked for plausibility.

- [ ] **TMP117 (main and probe): within +/-0.1 C at 37 C.** Compare against a
      calibrated reference (0.03 C or better) in a stable bath or dry-block at
      37 C, once for each sensor. If a sensor is outside +/-0.1 C, apply a
      one-point offset (the TMP117 offset register) and test again. Then check
      main against probe when side by side, and with the board powered and
      running, since MCU heat can shift the main sensor.
- [ ] Repeat the probe test **after waterproofing**, and measure its response
      time (how long it takes to follow a step from room temperature into
      37 C water). Coating and potting slow it down and may shift the reading.
- [ ] **SHT45 RH:** compare against a calibrated hygrometer, or saturated-salt
      solutions (NaCl about 75 % RH is the common point). Also check it
      recovers after condensation or a breath.
- [ ] **STC31 CO2:** repeat section 1.2 on the real board, now fed by the real
      TMP117 and SHT45 readings. The click test fed it from the same sensors,
      so this checks that nothing else on the board disturbs it. Look for
      self-heating from nearby parts (boost converter, MCU) shifting the
      temperature the sensor sees compared with the TMP117 reading.
- [ ] Cross-check all three at the real chamber conditions.

### Stage D: firmware for the real board (P1)

Project: `measurement_plate_firmware` (STM32L412KBUx). It builds and links with
the library but contains no application logic yet.

- [ ] **Full measurement cycle:** wake, read TMP117, read SHT45, write RH and
      temperature compensation to the STC31, start measurement, wait, read,
      timestamp, log, go back to sleep.
- [ ] **Deep sleep (Stop 2) and wake.** The RTC wake-up timer already wakes the
      Nucleo from Stop 2; reuse that. After wake, re-check clocks and
      peripherals. `HAL_GetTick` only advances while awake
      (`HAL_SuspendTick` / `HAL_ResumeTick` around the sleep).
- [ ] **Wait times in low power.** The STC31 measurement takes up to 110 ms
      (75 ms low-noise); the library uses `HAL_Delay(120)`, which keeps the MCU
      awake. Decide whether to stay awake or sleep through the wait. Other
      limits: STC31 power-up max 14 ms, sleep exit max 12 ms, SHT4x about
      10 ms.
- [ ] **STC31 power state.** Sleep, state save/restore and forced
      recalibration were never tested and are not implemented. Decide whether
      to use sleep between measurements; if you do, test the wake-up time and
      the effect on the reading.
- [ ] **Flash logging (GD25Q16, SPI).** Not tested: the Nucleo has no flash chip,
      so SPI flash implementations were blocked. Needs the real board. Define the
      log record (timestamp, T main, T probe, RH, CO2, status flags), handle
      sector erase and wear, and test power loss mid-write.
- [ ] **Timestamps / RTC.** Set and read the time, keep it across battery
      changes.
- [ ] **State machine and UART commands** (read out the log, set the time, set
      the interval, status).
- [ ] **Error handling.** `Error_Handler()` currently loops forever. On a
      sealed logger in a chamber that is a silent dead device: add a watchdog
      and a recorded fault code.
- [ ] **Low-battery behaviour.**
- [ ] **Switch the self-tests off** for the board build (`SELFTEST` is 1 in the
      bench project).

### Stage E: power and battery life (P2)

- [ ] **Measure Stop 2 current on the real board.** The budget is currently an
      estimate from datasheets. No board has been measured.
- [ ] Measure the active current per phase (I2C reads, STC31 measurement,
      flash write) and the duration of each.
- [ ] Rebuild the budget with measured numbers, mark each row "datasheet" or
      "measured" (`docs/power-budget.xlsx`), and compute the battery life for the
      chosen measurement interval.
- [ ] Run a real discharge test on a CR1220 at the chosen interval. Coin cell
      capacity falls steeply with pulsed load, so a computed figure alone is
      not enough.

### Stage F: integration in the chamber (P2)

- [ ] Run the board in a real chamber for at least one full measurement session.
- [ ] Compare the logged values against a reference throughout.
- [ ] Check that condensation and chamber humidity do not damage or drift the
      board. Consider conformal coating on everything except the sensor
      openings.
- [ ] **Probe ingress soak test.** Leave the finished probe submerged in culture
      medium (or saline) at 37 C for at least as long as a real run, logging the
      temperature and any I2C errors the whole time. Afterwards check for drift
      against the reference, corrosion on the pads and wire exit, and any
      leaching or colour change in the liquid. Repeat after decontamination.
      Any I2C errors or a drift that grows with time mean moisture is getting
      in.
- [ ] Confirm that the board fits the 6- and 12-well plates and sits where the
      probe can reach the air of interest.

---

## 3. Lessons already paid for

- I2C address 0x00 is the general call. Any device acknowledges it. An early
  SHT45 bug was an address defined as 0x00. Valid addresses are 0x08 to 0x77.
- No float printf under newlib-nano: print integer milli-units.
- Code outside the `USER CODE` blocks is overwritten when CubeMX regenerates.
- A `static` function in `main.c` conflicts with a library function of the same
  name. Delete the local copy when switching to a library function.
- If the ST-LINK virtual COM port stops responding, replug the USB cable.
