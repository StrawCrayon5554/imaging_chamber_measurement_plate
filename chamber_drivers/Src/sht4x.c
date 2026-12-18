#include "sht4x.h"
#include "sensirion_crc.h"

#define SHT4X_I2C_TIMEOUT_MS 100

int32_t sht4x_raw_to_mrh(uint16_t raw)
{
    /* RH = -6 + 125 * raw / 65535  ==  raw * 25000 / 13107 - 6000 (milli-%).
       Largest product is 65535 * 25000 = 1,638,375,000, which fits in int32. */
    int32_t mrh = (int32_t)raw * 25000 / 13107 - 6000;

    if (mrh < 0)      mrh = 0;
    if (mrh > 100000) mrh = 100000;
    return mrh;
}

int32_t sht4x_raw_to_mdeg(uint16_t raw)
{
    /* T = -45 + 175 * raw / 65535  ==  raw * 35000 / 13107 - 45000 (milli-degC).
       The product reaches 2,293,725,000, above INT32_MAX, so use unsigned. */
    return (int32_t)((uint32_t)raw * 35000u / 13107u) - 45000;
}

static HAL_StatusTypeDef sht4x_command_read6(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                             uint8_t cmd, uint8_t rx[6])
{
    HAL_StatusTypeDef st = HAL_I2C_Master_Transmit(hi2c, (uint16_t)(addr << 1),
                                                   &cmd, 1, SHT4X_I2C_TIMEOUT_MS);
    if (st != HAL_OK) {
        return st;
    }

    HAL_Delay(SHT4X_MEASURE_WAIT_MS);

    st = HAL_I2C_Master_Receive(hi2c, (uint16_t)(addr << 1), rx, 6, SHT4X_I2C_TIMEOUT_MS);
    if (st != HAL_OK) {
        return st;
    }
    return sensirion_check_words(rx, 2);
}

HAL_StatusTypeDef sht4x_read_serial(I2C_HandleTypeDef *hi2c, uint8_t addr, uint32_t *serial)
{
    uint8_t rx[6];
    HAL_StatusTypeDef st = sht4x_command_read6(hi2c, addr, SHT4X_CMD_READ_SERIAL, rx);
    if (st != HAL_OK) {
        return st;
    }
    /* Bytes 2 and 5 are CRCs: skip them. */
    *serial = ((uint32_t)rx[0] << 24) | ((uint32_t)rx[1] << 16)
            | ((uint32_t)rx[3] << 8)  |  (uint32_t)rx[4];
    return HAL_OK;
}

HAL_StatusTypeDef sht4x_read_raw(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                 uint16_t *t_raw, uint16_t *rh_raw)
{
    uint8_t rx[6];
    HAL_StatusTypeDef st = sht4x_command_read6(hi2c, addr, SHT4X_CMD_MEASURE_HIGH, rx);
    if (st != HAL_OK) {
        return st;
    }
    *t_raw  = (uint16_t)(((uint16_t)rx[0] << 8) | rx[1]);
    *rh_raw = (uint16_t)(((uint16_t)rx[3] << 8) | rx[4]);
    return HAL_OK;
}

HAL_StatusTypeDef sht4x_read_rh(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *rh_milli)
{
    uint16_t t_raw, rh_raw;
    HAL_StatusTypeDef st = sht4x_read_raw(hi2c, addr, &t_raw, &rh_raw);
    if (st != HAL_OK) {
        return st;
    }
    (void)t_raw;   /* temperature word deliberately unused: TMP117 is the T source */
    *rh_milli = sht4x_raw_to_mrh(rh_raw);
    return HAL_OK;
}
