/**
 * tmp117.h - TI TMP117 temperature sensor driver (register-style I2C chip).
 *
 * The result register is 16-bit, most significant byte first, signed, with a
 * resolution of 7.8125 milli-degC per count (= 125/16). Values are returned as
 * integer milli-degrees C because the nano C library has no float printf.
 */
#ifndef TMP117_H
#define TMP117_H

#include <stdint.h>
#include "stm32l4xx_hal.h"

#define TMP117_ADDR_ADD0_GND   0x48   /* ADD0 tied to GND (main board)        */
#define TMP117_ADDR_ADD0_VCC   0x49   /* ADD0 tied to V+ (probe board)        */

#define TMP117_REG_TEMP_RESULT 0x00
#define TMP117_REG_DEVICE_ID   0x0F
#define TMP117_DEVICE_ID       0x0117 /* low 12 bits; top 4 bits are revision */

/** Reset value of the result register (-256 C): no conversion finished yet. */
#define TMP117_RAW_NOT_READY   ((int16_t)0x8000)

/** Convert a raw result to milli-degC: raw * 125 / 16. */
int32_t tmp117_raw_to_mdeg(int16_t raw);

/** Read the raw signed result register. */
HAL_StatusTypeDef tmp117_read_raw(I2C_HandleTypeDef *hi2c, uint8_t addr, int16_t *raw);

/**
 * Read the temperature in milli-degC. *mdeg is written only on HAL_OK.
 * Returns HAL_BUSY if the register still holds the reset value 0x8000.
 */
HAL_StatusTypeDef tmp117_read_mdeg(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *mdeg);

/** Read the Device_ID register and check the low 12 bits equal 0x117. */
HAL_StatusTypeDef tmp117_check_id(I2C_HandleTypeDef *hi2c, uint8_t addr);

#endif /* TMP117_H */
