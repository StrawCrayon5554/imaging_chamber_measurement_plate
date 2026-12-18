/**
 * chamber_selftest.h - hardware-free tests of the pure functions (CRC and all
 * conversions). Needs no I2C and no sensors, so it can run at every boot or on
 * a PC (see tests/host).
 */
#ifndef CHAMBER_SELFTEST_H
#define CHAMBER_SELFTEST_H

#include <stdint.h>

/** Called once per check. report may be NULL. */
typedef void (*chamber_selftest_report_t)(const char *name, int32_t got,
                                          int32_t expected, int pass);

/** Run every check. Returns the number of failures (0 = all passed). */
int chamber_selftest_run(chamber_selftest_report_t report);

#endif /* CHAMBER_SELFTEST_H */
