# chamber_drivers

Shared I2C sensor drivers for the imaging-chamber CO2 / temperature / humidity
logger (ARU / ARC-MARiS vacation work, December 2026). Written for the STM32 HAL
on the L4 family (developed on a Nucleo-L476RG, target board is an STM32L412KBU6).

| Driver | Chip | I2C address | Style |
| --- | --- | --- | --- |
| `tmp117` | TI TMP117 temperature | 0x48 (main), 0x49 (probe board) | register (`HAL_I2C_Mem_Read`) |
| `sht4x` | Sensirion SHT45-AD1B / SHT40-BD1B humidity | 0x44 / 0x45 | command (transmit, wait, receive) |
| `stc31` | Sensirion STC31-C CO2 | 0x29 (0x2A to 0x2C selectable) | command, with CRC'd arguments |
| `sensirion_crc` | CRC-8 shared by SHT4x and STC31 | | |
| `chamber_selftest` | hardware-free tests of the CRC and all conversions | | |

**Never use I2C address 0x00.** It is the general call; every attached device
acknowledges it. A define of 0x00 for the SHT45 caused days of false hardware
suspicion. Valid 7-bit addresses are 0x08 to 0x77.

## Layout

```
Inc/    headers (add this folder to the include path)
Src/    sources (add this folder as a source location)
tests/host/   tests that run the real drivers on a PC against a fake I2C bus
              (NOT part of the firmware build, never add this folder to CubeIDE)
```

## Conventions

- Every function takes the I2C handle and the **7-bit** address; the drivers shift it left themselves.
- Every function returns `HAL_StatusTypeDef`. Output parameters are written **only on `HAL_OK`**.
- Drivers never print. Print in your own code, and capture `HAL_I2C_GetError(hi2c)` right after a failure if you want to log it (0x04 = no acknowledge, 0x02 = arbitration lost, 0x20 = timeout).
- All values are **integers in milli-units** (milli-degC, milli-%RH) because the nano C library has no float `printf`. CO2 is in ppm.
- CO2 ppm is signed and not clamped. Small negative readings near zero are normal for this sensor.

## Use in a CubeIDE project

Simplest: copy `Inc/*.h` into the project's `Core/Inc` and `Src/*.c` into `Core/Src`. It builds with no settings.

To share one copy between projects: add `chamber_drivers` as a git submodule, then in CubeIDE use *New > Folder > Advanced > Link to alternate location* for `Src`, and add `Inc` under *Project > Properties > C/C++ Build > Settings > MCU GCC Compiler > Include paths*. Use paths relative to the workspace so it works on other machines. Do not link the `tests` folder.

The files include `stm32l4xx_hal.h`. For another STM32 family, change that one include.

```c
#include "tmp117.h"
#include "sht4x.h"
#include "stc31.h"

/* once, after power-up */
if (stc31_check_product(&hi2c1, STC31_ADDR_DEFAULT) != HAL_OK) { /* sensor missing */ }
stc31_set_mode(&hi2c1, STC31_ADDR_DEFAULT, STC31_MODE_CO2_IN_AIR_0_100);

/* every measurement */
int32_t t_mdeg, rh_milli, ppm;
if (tmp117_read_mdeg(&hi2c1, TMP117_ADDR_ADD0_GND, &t_mdeg) == HAL_OK &&
    sht4x_read_rh(&hi2c1, SHT4X_ADDR_AD1B, &rh_milli) == HAL_OK) {
    stc31_measure_blocking(&hi2c1, STC31_ADDR_DEFAULT, rh_milli, t_mdeg,
                           STC31_PRESSURE_DEFAULT_MBAR, &ppm);
}
```

`stc31_measure_blocking` stays awake for about 120 ms. For low-power firmware use
the split calls instead: `stc31_set_compensation`, `stc31_start_measurement`, wait
`STC31_MEASURE_WAIT_MS` with a timer of your choice, then `stc31_read_ppm`.

To run the pure-function tests on the board at boot:

```c
int failures = chamber_selftest_run(my_report_function);  /* report may be NULL */
```

## Run the tests on a PC

From the repo root, with gcc installed:

```
gcc -std=c11 -Wall -Wextra -Wconversion -Werror -I tests/host -I Inc Src/*.c tests/host/run_host_tests.c -o host_tests
./host_tests
```

It must print `51 checks, 0 failed`. The tests run the real driver code against a
fake I2C bus and check the exact bytes sent, the reply parsing, and the CRC
handling. The expected CRC bytes were computed with a separate implementation,
not by the code under test.

## What has and has not been verified

**Verified on real hardware** (the bench code this library was refactored from,
Nucleo-L476RG with breakout sensors): the CRC against the datasheet vector and a
live SHT45 serial number, the TMP117 temperature read, the SHT45 serial and
humidity reads, the STC31 product identifier, gas-mode set, compensation writes,
and measurement reads.

**New in this library and NOT yet run on hardware** (verified on a PC only):
- the split into separate functions and the new file layout;
- `sht4x_read_raw` checks the CRC of both words (the bench code checked only the humidity word);
- `tmp117_read_mdeg` returns `HAL_BUSY` when the register holds the reset value 0x8000;
- `tmp117_check_id` ignores the 4 revision bits (the bench code compared the full word);
- `stc31_check_product` ignores the revision byte;
- `stc31_read_ppm` / `stc31_start_measurement` used separately.

Run each on hardware after integrating, before trusting it.

**Not validated: the STC31 CO2 accuracy.** The sensor responds and the signal is
about plus or minus 1,000 ppm noisy in standard mode, but it has never been
checked against a reference gas. A breath test gave large negative readings
instead of a strong positive one, probably a temperature or humidity
compensation problem, which is unconfirmed. See the handover document.

## Not implemented

Sleep and wake (0x3677), state save and restore (0x3752, 0xE133, 0x3650), forced
recalibration (0x3661), self-test (0x365B), offset read and write (0x370A,
0x3608), disabling the CRC (0x3768), and the SHT4x heater and soft reset. None
of these was tested on hardware, so none is included. The datasheet notes are in
the handover document.

The gas-mode constants other than `STC31_MODE_CO2_IN_AIR_0_100` (0x0011) were
transcribed from partly cut-off datasheet screenshots. Check them against the
datasheet table before use.

## Differences from the bench code

| Bench code (main.c) | This library |
| --- | --- |
| `sht_crc8` | `sensirion_crc8` |
| `sht45_read_rh` | `sht4x_read_rh` |
| `sht4x_raw_to_mrh` | same name |
| `tmp117_read_mdeg` | same name, plus `HAL_BUSY` on 0x8000 |
| `stc31_measure_ppm(...)` | `stc31_measure_blocking(...)`, now also split into start and read |
| `stc31_*_to_input`, `stc31_raw_to_ppm` | same names |
