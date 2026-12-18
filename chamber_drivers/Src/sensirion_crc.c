#include "sensirion_crc.h"

uint8_t sensirion_crc8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = SENSIRION_CRC_INIT;

    for (uint8_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            if (crc & 0x80) {
                crc = (uint8_t)((crc << 1) ^ SENSIRION_CRC_POLY);
            } else {
                crc = (uint8_t)(crc << 1);
            }
        }
    }
    return crc;
}

HAL_StatusTypeDef sensirion_check_words(const uint8_t *buf, uint8_t n_words)
{
    for (uint8_t i = 0; i < n_words; i++) {
        const uint8_t *w = &buf[i * 3];
        if (sensirion_crc8(w, 2) != w[2]) {
            return HAL_ERROR;
        }
    }
    return HAL_OK;
}
