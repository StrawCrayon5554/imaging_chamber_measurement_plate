/**
 * sensirion_crc.h - CRC-8 used by the Sensirion SHT4x and STC3x sensors.
 *
 * Polynomial 0x31, initial value 0xFF, no reflection, final XOR 0x00.
 * Test vector: {0xBE, 0xEF} -> 0x92.
 */
#ifndef SENSIRION_CRC_H
#define SENSIRION_CRC_H

#include <stdint.h>
#include "stm32l4xx_hal.h"

#define SENSIRION_CRC_POLY 0x31
#define SENSIRION_CRC_INIT 0xFF

/** CRC-8 over len bytes. len == 0 returns SENSIRION_CRC_INIT (0xFF). */
uint8_t sensirion_crc8(const uint8_t *data, uint8_t len);

/**
 * Check a buffer made of n_words repeating groups of [data MSB, data LSB, CRC].
 * Returns HAL_OK if every group's CRC matches, otherwise HAL_ERROR.
 */
HAL_StatusTypeDef sensirion_check_words(const uint8_t *buf, uint8_t n_words);

#endif /* SENSIRION_CRC_H */
