/**
 * stc31.h - Sensirion STC31-C CO2 sensor driver (command-style I2C chip).
 *
 * Datasheet used: STC31-C v3.5 (Sept 2025).
 *
 * Typical use, per measurement:
 *   stc31_set_compensation(h, a, rh_milli, temp_milli, 1013);
 *   stc31_start_measurement(h, a);
 *   ... wait STC31_MEASURE_WAIT_MS (any way you like, e.g. a timer) ...
 *   stc31_read_ppm(h, a, &ppm);
 * or the blocking helper stc31_measure_blocking() which does all of that.
 * Call stc31_set_mode() once after power-up before the first measurement.
 *
 * NOT IMPLEMENTED (not tested on hardware): sleep and wake (0x3677), state
 * save/restore (0x3752, 0xE133, 0x3650), forced recalibration (0x3661),
 * self-test (0x365B), offset read/write (0x370A, 0x3608), and disabling the
 * CRC (0x3768). See the handover document for the datasheet notes.
 *
 * ppm values are signed and are NOT clamped: near zero the sensor legitimately
 * reports small negative values, and clamping hides information while debugging.
 */
#ifndef STC31_H
#define STC31_H

#include <stdint.h>
#include "stm32l4xx_hal.h"

#define STC31_ADDR_DEFAULT          0x29   /* 0x2A..0x2C selectable          */

#define STC31_CMD_SET_MODE          0x3615 /* set binary gas / measure mode  */
#define STC31_CMD_SET_RH            0x3624
#define STC31_CMD_SET_TEMPERATURE   0x361E
#define STC31_CMD_SET_PRESSURE      0x362F
#define STC31_CMD_MEASURE           0x3639
#define STC31_CMD_PRODUCT_ID_1      0x367C
#define STC31_CMD_PRODUCT_ID_2      0xE102

/*
 * Gas modes (argument of STC31_CMD_SET_MODE). Transcribed from datasheet
 * screenshots in which the table was partly cut off: VERIFY AGAINST THE
 * DATASHEET before relying on any code other than 0x0011, which is the only
 * one used on the bench (CO2 in air, 0..100 vol%).
 */
#define STC31_MODE_CO2_IN_N2_0_100    0x0010
#define STC31_MODE_CO2_IN_AIR_0_100   0x0011
#define STC31_MODE_CO2_IN_N2_0_40     0x0012
#define STC31_MODE_CO2_IN_AIR_0_40    0x0013
/* Low-noise modes (max measure time 75 ms; filter cannot be combined with sleep). */
#define STC31_MODE_LOWNOISE_N2_0_100  0x0000
#define STC31_MODE_LOWNOISE_AIR_0_100 0x0001
#define STC31_MODE_LOWNOISE_N2_0_25   0x0002
#define STC31_MODE_LOWNOISE_AIR_0_25  0x0003  /* unverified: cut off in screenshot */

#define STC31_PRODUCT_NUMBER          0x08010304UL  /* low 8 bits = revision, may change */
#define STC31_PRODUCT_MASK_NO_REV     0xFFFFFF00UL

#define STC31_PRESSURE_DEFAULT_MBAR   1013   /* valid range 600..1500 mbar */
#define STC31_MEASURE_WAIT_MS         120    /* datasheet max 110 ms (75 ms low-noise) */

/* ---- conversions (pure functions) ---- */

/** Raw gas word to ppm: (raw - 16384) * 15625 / 512. Equals vol% = (raw - 2^14)/2^15 * 100. */
int32_t stc31_raw_to_ppm(uint16_t raw);

/** Humidity in milli-%RH (clamped 0..100000) to the sensor input word: RH% * 65535 / 100. */
uint16_t stc31_rh_to_input(int32_t rh_milli_pct);

/** Temperature in milli-degC to the sensor input word (signed, degC * 200). */
int16_t stc31_temp_to_input(int32_t t_milli_c);

/* ---- low-level frames ---- */

/** Write a 2-byte command with no argument. */
HAL_StatusTypeDef stc31_write_cmd(I2C_HandleTypeDef *hi2c, uint8_t addr, uint16_t cmd);

/** Write a command with a 16-bit argument and its CRC (CRC covers the argument only). */
HAL_StatusTypeDef stc31_write_arg(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                  uint16_t cmd, uint16_t arg);

/* ---- identity ---- */

/** Read the product number and the 8-byte ASCII serial. All six CRCs are checked
    before the outputs are written. */
HAL_StatusTypeDef stc31_read_product_id(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                        uint32_t *product, uint8_t serial[8]);

/** HAL_OK if the product number matches STC31-C, ignoring the revision byte. */
HAL_StatusTypeDef stc31_check_product(I2C_HandleTypeDef *hi2c, uint8_t addr);

/* ---- configuration and measurement ---- */

HAL_StatusTypeDef stc31_set_mode(I2C_HandleTypeDef *hi2c, uint8_t addr, uint16_t mode);

/** Write humidity, temperature and pressure compensation (in that order). */
HAL_StatusTypeDef stc31_set_compensation(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                         int32_t rh_milli_pct, int32_t temp_milli_c,
                                         uint16_t pressure_mbar);

/** Send the measure command. The result is ready after STC31_MEASURE_WAIT_MS. */
HAL_StatusTypeDef stc31_start_measurement(I2C_HandleTypeDef *hi2c, uint8_t addr);

/** Read the result. Only the gas word's CRC is checked. *ppm written only on HAL_OK. */
HAL_StatusTypeDef stc31_read_ppm(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *ppm);

/** Compensation + start + HAL_Delay(STC31_MEASURE_WAIT_MS) + read. Blocks ~120 ms. */
HAL_StatusTypeDef stc31_measure_blocking(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                         int32_t rh_milli_pct, int32_t temp_milli_c,
                                         uint16_t pressure_mbar, int32_t *ppm);

#endif /* STC31_H */
