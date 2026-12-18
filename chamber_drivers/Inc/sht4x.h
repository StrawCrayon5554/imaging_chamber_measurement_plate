/**
 * sht4x.h - Sensirion SHT4x (SHT45, SHT40) humidity/temperature driver.
 *
 * Command-style I2C chip: write a 1-byte command, wait, read 6 bytes
 *   [T MSB, T LSB, T CRC, RH MSB, RH LSB, RH CRC].
 * Humidity comes second in the reply, so the whole 6 bytes are always read.
 *
 * Addresses: SHT45-AD1B = 0x44, SHT40-BD1B = 0x45. NEVER use 0x00: that is the
 * I2C general call and every attached device acknowledges it.
 */
#ifndef SHT4X_H
#define SHT4X_H

#include <stdint.h>
#include "stm32l4xx_hal.h"

#define SHT4X_ADDR_AD1B            0x44   /* SHT45-AD1B (main board)        */
#define SHT4X_ADDR_BD1B            0x45   /* SHT40-BD1B (Mikroe click only) */

#define SHT4X_CMD_MEASURE_HIGH     0xFD   /* high repeatability, max 8.3 ms */
#define SHT4X_CMD_MEASURE_MEDIUM   0xF6   /* max 4.5 ms (not used yet)      */
#define SHT4X_CMD_MEASURE_LOW      0xE0   /* max 1.6 ms (not used yet)      */
#define SHT4X_CMD_READ_SERIAL      0x89

#define SHT4X_MEASURE_WAIT_MS      10     /* datasheet example waits 10 ms  */

/** Raw humidity word to milli-%RH, clamped to 0..100000. */
int32_t sht4x_raw_to_mrh(uint16_t raw);

/** Raw temperature word to milli-degC (-45 + 175 * raw / 65535). */
int32_t sht4x_raw_to_mdeg(uint16_t raw);

/** Read the 32-bit serial number (CRC checked). */
HAL_StatusTypeDef sht4x_read_serial(I2C_HandleTypeDef *hi2c, uint8_t addr, uint32_t *serial);

/** One high-precision measurement: both raw words, both CRCs checked. */
HAL_StatusTypeDef sht4x_read_raw(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                 uint16_t *t_raw, uint16_t *rh_raw);

/** Measure and return humidity in milli-%RH. *rh_milli is written only on HAL_OK. */
HAL_StatusTypeDef sht4x_read_rh(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *rh_milli);

#endif /* SHT4X_H */
