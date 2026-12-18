# Firmware guide

Firmware for the CO2 / temperature / humidity logger for the imaging chambers
(STM32L412 target, developed on an STM32L476 Nucleo). Written 2026-12-18 at the
end of the ARU vacation work. Read `next-steps.md` for what is left
to do; this file explains what exists and how it fits together.

Every statement is tagged so you know how far to trust it:

| Tag | Meaning |
|---|---|
| **[HW]** | Ran on the Nucleo bench setup and the output was checked |
| **[HOST]** | Tested on a PC against a fake I2C bus, never run on hardware |
| **[BUILD]** | Compiles and links for the real target (STM32L412), never run |
| **[PLAN]** | Design intent from the power-budget notes. Not confirmed on hardware. Items marked ASSUMED or VERIFY there are still unconfirmed |

---

## 1. Projects and repository layout

```
measurement_plate/                 (one git repo)
  chamber_drivers/                 shared sensor drivers (section 3)
  nucleo_bench_firmware/           bench project, STM32L476RG Nucleo
  measurement_plate_firmware/      project for the real board, STM32L412KBUx
```

- **`nucleo_bench_firmware`** [HW]: the experiments. Sensors on a breadboard
  (TMP117, SHT45, and a Mikroe Environment 5 click carrying the STC31-C).
  Wake-up and Stop 2 loop, UART self-tests. Its `main.c` now uses the shared
  library for CRC, TMP117, SHT4x and STC31. Read it for worked examples.
- **`measurement_plate_firmware`** [BUILD]: generated for the real MCU. It
  builds and links with the library but contains **no application logic**.
  Nothing has run on the real board.
- **`chamber_drivers`**: the I2C drivers. See `chamber_drivers/README.md` for
  the full API. The bench project and the board project both compile the same
  copy.

### Opening and building

1. In CubeIDE: *File > Import > Existing Projects into Workspace*, select the
   `measurement_plate` folder, leave "Copy projects into workspace" unticked.
   Only folders with a `.project` file import; `chamber_drivers` is a plain
   folder and is linked into each project, not imported.
2. To link the library into a project (done in both projects already):
   - *New > Folder > Advanced > Link to alternate location*, path
     `PARENT-1-PROJECT_LOC/chamber_drivers/Src`, name `chamber_drivers_src`.
   - *Properties > C/C++ General > Paths and Symbols > Source Location >
     Add Folder*, tick `chamber_drivers_src`. A linked folder that is not
     listed here is shown but never compiled, and the link fails with
     "undefined reference".
   - *Properties > C/C++ Build > Settings > Tool Settings > **MCU GCC
     Compiler** > Include paths*: `${ProjDirPath}/../chamber_drivers/Inc`.
     It must be under the C compiler, not the assembler, and for all
     configurations.
3. Never link or import `chamber_drivers/tests`.
4. Code outside the `USER CODE BEGIN/END` blocks is overwritten when CubeMX
   regenerates the project.

---

## 2. What the firmware talks to

| Device | Bus / address | Role |
|---|---|---|
| TMP117 (main board) | I2C 0x48 | temperature next to the STC31, also the STC31's temperature input |
| TMP117 (probe board) | I2C 0x49 | temperature in the culture well (must be waterproofed) |
| SHT45-AD1B | I2C 0x44 | relative humidity, also the STC31's RH input |
| STC31-C | I2C 0x29 | CO2 by thermal conductivity. Fitted by hand, not by JLCPCB |
| GD25Q16 flash | SPI | log storage (2 MB). Not tested: the Nucleo has no such chip |

- I2C timing value is `0x00100D14` for the bench project [HW]. **Check that the
  board project has the same value at its own clock settings.**
- **Never use address 0x00.** It is the general call and every attached device
  acknowledges it. An SHT45 address defined as 0x00 caused days of false
  suspicion. Valid 7-bit addresses are 0x08 to 0x77.
- The pin map, the I2C bus wiring and the board's part numbers are in
  `hardware.md` and the handover document.

---

## 3. The driver library

Full API in `chamber_drivers/README.md`. Summary:

| Module | Main functions | Status |
|---|---|---|
| `sensirion_crc` | `sensirion_crc8`, `sensirion_check_words` | [HW] [HOST] |
| `tmp117` | `tmp117_read_mdeg`, `tmp117_read_raw`, `tmp117_check_id`, `tmp117_raw_to_mdeg` | [HW] main sensor [HOST]. The probe at 0x49 never tested |
| `sht4x` | `sht4x_read_rh`, `sht4x_read_raw`, `sht4x_read_serial`, `sht4x_raw_to_mrh`, `sht4x_raw_to_mdeg` | [HW] [HOST] |
| `stc31` | `stc31_read_product_id`, `stc31_check_product`, `stc31_set_mode`, `stc31_set_compensation`, `stc31_start_measurement`, `stc31_read_ppm`, `stc31_measure_blocking` | [HW] equivalent bench code [HOST] |
| `chamber_selftest` | `chamber_selftest_run(report_cb)` | [HW] conversions and CRC [HOST] |

Conventions that matter:

- Every function takes the I2C handle and the **7-bit** address (the driver
  shifts it) and returns `HAL_StatusTypeDef`.
- Output parameters are written **only on `HAL_OK`**.
- Values are integers in milli-units (milli-degC, milli-%RH). CO2 is signed
  ppm and **not clamped**. There is no float `printf` under newlib-nano.
- `tmp117_read_mdeg` returns `HAL_BUSY` if the result register still holds the
  reset value `0x8000` (no conversion finished yet).
- `sht4x_read_rh` checks the CRC of both words. The bench code before the
  library checked only the humidity word, so an occasional `HAL_ERROR` that
  did not occur before points to real bus noise.
- `stc31_read_ppm` checks only the gas word's CRC.
- `stc31_measure_blocking` writes the compensation, starts the measurement,
  waits `STC31_MEASURE_WAIT_MS` (120 ms) with `HAL_Delay`, then reads. **It
  keeps the MCU awake for the whole wait** (see section 6).
- The drivers never print. Capture `HAL_I2C_GetError()` right after a failure
  if you want it logged (0x04 no acknowledge, 0x02 arbitration lost, 0x20
  timeout).

### Integer conversions

| Quantity | Formula |
|---|---|
| TMP117 temperature | milli-degC = raw x 125 / 16 (raw is a signed 16-bit word) |
| SHT4x humidity | milli-%RH = raw x 25000 / 13107 - 6000, clamped to 0 to 100000 |
| SHT4x temperature | `(int32_t)((uint32_t)raw * 35000u / 13107u) - 45000` (the product needs unsigned) |
| STC31 CO2 | ppm = (raw - 16384) x 15625 / 512 |
| STC31 RH input | RH% x 65535 / 100 |
| STC31 temperature input | degC x 200 (milli-degC / 5) |
| STC31 pressure input | mbar, default 1013 (range 600 to 1500) |

Sensirion CRC-8: polynomial 0x31, initial value 0xFF. Datasheet check:
`{0xBE, 0xEF}` gives `0x92`.

---

## 4. Measurement sequence

The STC31 must be given temperature and humidity **before** it measures, so the
sensors cannot all be read in parallel.

1. Start the TMP117 conversions (main and probe can run at the same time) and
   read the SHT45. [PLAN]
2. Write RH, temperature and pressure to the STC31 (the library does the
   write in that order). [HW]
3. Start the STC31 measurement and wait for it (max 110 ms standard mode, 75 ms
   low-noise). [HW]
4. Read the result and the temperature and RH values, build a record, log it.

Notes:

- Feed the STC31 the **main-board** TMP117, which sits near it, not the probe
  in the liquid. The probe reading is logged separately.
- Alternative (option B): use the previous sample's T and RH for the STC31.
  Saves awake time, acceptable only if the environment changes slowly. Pick one
  and document it.
- Pressure is fixed at 1013 mbar (no pressure sensor).
- Sensor timing: SHT4x high repeatability max 8.3 ms (the library waits 10 ms).
  STC31 power-up max 14 ms, sleep exit max 12 ms. TMP117 one-shot about 124 ms
  typical at the default averaging [PLAN, verify in the datasheet].

Sketch (not compiled; the I2C handle name in the board project may differ):

```c
int32_t t_main, t_probe, rh, ppm;
HAL_StatusTypeDef st_t  = tmp117_read_mdeg(&hi2c1, TMP117_ADDR_ADD0_GND, &t_main);
HAL_StatusTypeDef st_p  = tmp117_read_mdeg(&hi2c1, TMP117_ADDR_ADD0_VCC, &t_probe);
HAL_StatusTypeDef st_rh = sht4x_read_rh(&hi2c1, SHT4X_ADDR_AD1B, &rh);
HAL_StatusTypeDef st_co = HAL_ERROR;
if (st_t == HAL_OK && st_rh == HAL_OK) {
    st_co = stc31_measure_blocking(&hi2c1, STC31_ADDR_DEFAULT, rh, t_main,
                                   STC31_PRESSURE_DEFAULT_MBAR, &ppm);
}
```

Set the STC31 gas mode once at start-up:
`stc31_set_mode(&hi2c1, STC31_ADDR_DEFAULT, <mode>)`. Check the product ID
first: `stc31_check_product()` ignores the revision byte.

---

## 5. Settings to consider

**STC31 gas mode.** Defined in `stc31.h`:

| Constant | Code | Status |
|---|---|---|
| `STC31_MODE_CO2_IN_AIR_0_100` | 0x0011 | verified against the datasheet. **All bench CO2 readings so far used this mode** |
| `STC31_MODE_CO2_IN_N2_0_100` | 0x0010 | unverified |
| `STC31_MODE_CO2_IN_N2_0_40` | 0x0012 | unverified |
| `STC31_MODE_CO2_IN_AIR_0_40` | 0x0013 | unverified. The operational notes also plan to use it, and the 0 to 40 % range suits a 5 % target |
| low-noise `0x0000` to `0x0003` | | unverified |

Re-check every unverified code in the datasheet before using it. The balance
gas of the real mixture decides "in air" versus "in N2". The target is 5 %
CO2 (50,000 ppm).

**Other settings:**

- **Compensation inputs.** The STC31 output depends strongly on its
  temperature input, and much more in the 0 to 100 % mode than in the
  0 to 40 % mode. Whatever you feed it must be the real temperature at the
  sensor, not a lagging or distant one. This is the leading suspect for the
  breath-test failure (readings near -24,000 ppm), but not proven.
- **Automatic self calibration (ASC) and forced recalibration (FRC).**
  Datasheet section 3.3.8 has not been read. FRC and sleep/state-restore are not
  implemented. See `next-steps.md`.
- **TMP117 conversion mode.** The library only reads the result register, so
  the chip runs in its default continuous mode. The budget assumes shutdown with
  one-shot conversions (0.15 uA floor), which needs config-register writes
  that do not exist yet. The averaging setting sets the conversion time; reducing
  it shortens the wait.
- **SHT4x repeatability.** `SHT4X_CMD_MEASURE_HIGH` (0xFD) is used. Lower
  repeatability commands are defined but unused.
- **I2C timing** (`0x00100D14` in the bench) and the system clock (bench uses
  MSI at 4 MHz).
- **Final build:** set `SELFTEST` to 0, disable debug in Stop mode (it raises
  the Stop current) and do not leave floating pins.
- **Sampling interval.** The notes plan 10, 30 or 60 s. At 10 s the 2 MB flash
  fills in about 15 days. Choose it together with the supervisor.

---

## 6. Power modes and the wake cycle

Design intent [PLAN]: sleep in Stop 2 with only the RTC running, wake on the
RTC timer, take a sample, go back to sleep.

What has been done [HW, Nucleo]:

- RTC wake-up timer (about 5 s on the bench: counter 4 with the 1 Hz clock
  gives counter + 1 seconds), callback sets a flag.
- Loop: if the flag is set, take the measurements; then

```c
__disable_irq();
if (!wake_flag) {
    HAL_SuspendTick();                       // stop SysTick
    HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI);
    HAL_ResumeTick();
}
__enable_irq();
```

- `HAL_GetTick` and therefore `HAL_Delay` only advance while the MCU is awake.
  Use a different timer if you need to wait while asleep.

What is not done:

- **No low-power waits.** Every library wait is a blocking `HAL_Delay` in Run
  mode. The power budget assumes an awake window of about 15 ms per sample, but
  the waits alone are about 235 ms (TMP117 one-shot plus STC31). Either sleep
  through them (timer wake) or shorten them. See `docs/power-budget.md`.
- Peripherals are not disabled and pins are not set to low-leakage states
  before Stop 2. The budget's leakage allowance is only 0.5 uA in total.
- The clock after Stop 2 is chosen by `STOPWUCK` (MSI or HSI16). The bench runs
  on MSI so nothing needed re-configuring. Check the reference manual if you
  change the system clock.
- The TMP117 shutdown and STC31 sleep floors in the budget have never been
  measured.

---

## 7. Flash logging plan (GD25Q16) [PLAN, untested]

From the operational notes. Nothing here has run: the Nucleo has no flash chip,
so the SPI lessons were blocked.
 
- 2 MB total. 16-byte records give 131,072 records. Fill time at 10, 30, 60 s
  is about 15, 45, 91 days. Use 8-byte records to log longer.
- **Pre-erase the whole chip before deployment and verify it is blank.** Do not
  erase at run time: an erase draws much more current for much longer than a
  page program, which is hard on a coin cell. (The first version of these
  notes quoted a 25 mA input limit from a different converter, the TPS63900,
  which is not used on this board. The TPSM81299 plus TPS7A0233 supply on the
  board has not been checked for this.) Runtime then only programs
  already-erased pages.
- **Batch 16 records per 256-byte page** in RAM (SRAM is retained in Stop 2)
  and program once per full page. This cuts write charge about 16 times. A
  reset or brown-out loses the unflushed records (up to 15).
- Put the flash in deep power-down between writes (about 1 uA versus about
  11 uA standby). Send the release command and wait the datasheet's release
  time. Check the write-in-progress bit first and never enter deep
  power-down mid-program.
- Track the write pointer. Options: scan for the first erased page at boot, or
  keep it in backup registers. Test recovery after a forced reset.
- Do not start an STC31 measurement and a flash program at the same time. Keep
  the current peaks apart.
 
Suggested record (define it before you write the code): timestamp, main
temperature, probe temperature, RH, CO2, status flags.

---

## 8. Not implemented / not tested

- The whole application on the real board: cycle, Stop 2 with the real parts,
  flash logging, timestamps, UART commands, state machine.
- TMP117 one-shot and shutdown. STC31 sleep, state save/restore, FRC.
- Probe TMP117 at 0x49 on hardware.
- Watchdog and fault recording. `Error_Handler()` currently loops forever,
  which on a sealed logger is a silent dead device.
- Low-battery behaviour.
- CO2 accuracy. The library reproduces the bench code, but accuracy has never
  been shown against a reference.

---

## 9. Testing

- **On a PC:** `gcc -std=c11 -Wall -Wextra -Wconversion -Werror -I tests/host
  -I Inc Src/*.c tests/host/run_host_tests.c -o host_tests` in
  `chamber_drivers`, then run `host_tests`. It checks exact frame bytes, reply
  parsing, CRC rejection and error handling against a fake bus (51 checks).
- **On a target:** `chamber_selftest_run(report_cb)` runs the hardware-free
  checks (CRC, conversion edge cases) and returns the number of failures. The
  report callback receives name, got value and expected value.

