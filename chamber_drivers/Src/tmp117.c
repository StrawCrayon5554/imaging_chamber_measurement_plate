#include "tmp117.h"

#define TMP117_I2C_TIMEOUT_MS 100

int32_t tmp117_raw_to_mdeg(int16_t raw)
{
    /* Multiply first, then divide. |raw * 125| <= 4,096,000, so int32 is safe. */
    return (int32_t)raw * 125 / 16;
}

static HAL_StatusTypeDef tmp117_read_reg16(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                           uint8_t reg, uint16_t *value)
{
    uint8_t data[2];
    HAL_StatusTypeDef st = HAL_I2C_Mem_Read(hi2c, (uint16_t)(addr << 1), reg,
                                            I2C_MEMADD_SIZE_8BIT, data, 2,
                                            TMP117_I2C_TIMEOUT_MS);
    if (st != HAL_OK) {
        return st;
    }
    *value = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
    return HAL_OK;
}

HAL_StatusTypeDef tmp117_read_raw(I2C_HandleTypeDef *hi2c, uint8_t addr, int16_t *raw)
{
    uint16_t value;
    HAL_StatusTypeDef st = tmp117_read_reg16(hi2c, addr, TMP117_REG_TEMP_RESULT, &value);
    if (st != HAL_OK) {
        return st;
    }
    *raw = (int16_t)value;
    return HAL_OK;
}

HAL_StatusTypeDef tmp117_read_mdeg(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *mdeg)
{
    int16_t raw;
    HAL_StatusTypeDef st = tmp117_read_raw(hi2c, addr, &raw);
    if (st != HAL_OK) {
        return st;
    }
    if (raw == TMP117_RAW_NOT_READY) {
        return HAL_BUSY;
    }
    *mdeg = tmp117_raw_to_mdeg(raw);
    return HAL_OK;
}

HAL_StatusTypeDef tmp117_check_id(I2C_HandleTypeDef *hi2c, uint8_t addr)
{
    uint16_t id;
    HAL_StatusTypeDef st = tmp117_read_reg16(hi2c, addr, TMP117_REG_DEVICE_ID, &id);
    if (st != HAL_OK) {
        return st;
    }
    return ((id & 0x0FFF) == TMP117_DEVICE_ID) ? HAL_OK : HAL_ERROR;
}
