#include "stc31.h"
#include "sensirion_crc.h"

#define STC31_I2C_TIMEOUT_MS 100

/* ---- conversions ---- */

int32_t stc31_raw_to_ppm(uint16_t raw)
{
    /* Largest product: 49151 * 15625 = 767,984,375, fits in int32. */
    return ((int32_t)raw - 16384) * 15625 / 512;
}

uint16_t stc31_rh_to_input(int32_t rh_milli_pct)
{
    if (rh_milli_pct < 0)      rh_milli_pct = 0;
    if (rh_milli_pct > 100000) rh_milli_pct = 100000;
    /* 100000 * 13107 = 1,310,700,000 fits in int32; result 65535 at 100 %. */
    return (uint16_t)(rh_milli_pct * 13107 / 20000);
}

int16_t stc31_temp_to_input(int32_t t_milli_c)
{
    /* degC * 200 == milli-degC / 5. Clamp to the int16 range. */
    int32_t v = t_milli_c / 5;
    if (v > 32767)  v = 32767;
    if (v < -32768) v = -32768;
    return (int16_t)v;
}

/* ---- low-level frames ---- */

HAL_StatusTypeDef stc31_write_cmd(I2C_HandleTypeDef *hi2c, uint8_t addr, uint16_t cmd)
{
    uint8_t tx[2];
    tx[0] = (uint8_t)(cmd >> 8);
    tx[1] = (uint8_t)(cmd & 0xFF);
    return HAL_I2C_Master_Transmit(hi2c, (uint16_t)(addr << 1), tx, 2, STC31_I2C_TIMEOUT_MS);
}

HAL_StatusTypeDef stc31_write_arg(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                  uint16_t cmd, uint16_t arg)
{
    uint8_t tx[5];
    tx[0] = (uint8_t)(cmd >> 8);
    tx[1] = (uint8_t)(cmd & 0xFF);
    tx[2] = (uint8_t)(arg >> 8);
    tx[3] = (uint8_t)(arg & 0xFF);
    tx[4] = sensirion_crc8(&tx[2], 2);   /* CRC over the argument only */
    return HAL_I2C_Master_Transmit(hi2c, (uint16_t)(addr << 1), tx, 5, STC31_I2C_TIMEOUT_MS);
}

/* ---- identity ---- */

HAL_StatusTypeDef stc31_read_product_id(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                        uint32_t *product, uint8_t serial[8])
{
    uint8_t rx[18];

    /* Two separate write transactions, then one 18-byte read. */
    HAL_StatusTypeDef st = stc31_write_cmd(hi2c, addr, STC31_CMD_PRODUCT_ID_1);
    if (st != HAL_OK) return st;
    st = stc31_write_cmd(hi2c, addr, STC31_CMD_PRODUCT_ID_2);
    if (st != HAL_OK) return st;
    st = HAL_I2C_Master_Receive(hi2c, (uint16_t)(addr << 1), rx, 18, STC31_I2C_TIMEOUT_MS);
    if (st != HAL_OK) return st;

    /* Six words, each [data, data, CRC]. Validate everything before writing outputs. */
    st = sensirion_check_words(rx, 6);
    if (st != HAL_OK) return st;

    /* Product number = words 1-2 (rx[2] is a CRC, skip it). */
    *product = ((uint32_t)rx[0] << 24) | ((uint32_t)rx[1] << 16)
             | ((uint32_t)rx[3] << 8)  |  (uint32_t)rx[4];

    /* Serial number = words 3-6, skipping the CRCs at rx[8], rx[11], rx[14], rx[17]. */
    serial[0] = rx[6];  serial[1] = rx[7];
    serial[2] = rx[9];  serial[3] = rx[10];
    serial[4] = rx[12]; serial[5] = rx[13];
    serial[6] = rx[15]; serial[7] = rx[16];
    return HAL_OK;
}

HAL_StatusTypeDef stc31_check_product(I2C_HandleTypeDef *hi2c, uint8_t addr)
{
    uint32_t product;
    uint8_t serial[8];
    HAL_StatusTypeDef st = stc31_read_product_id(hi2c, addr, &product, serial);
    if (st != HAL_OK) return st;
    return ((product & STC31_PRODUCT_MASK_NO_REV) ==
            (STC31_PRODUCT_NUMBER & STC31_PRODUCT_MASK_NO_REV)) ? HAL_OK : HAL_ERROR;
}

/* ---- configuration and measurement ---- */

HAL_StatusTypeDef stc31_set_mode(I2C_HandleTypeDef *hi2c, uint8_t addr, uint16_t mode)
{
    return stc31_write_arg(hi2c, addr, STC31_CMD_SET_MODE, mode);
}

HAL_StatusTypeDef stc31_set_compensation(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                         int32_t rh_milli_pct, int32_t temp_milli_c,
                                         uint16_t pressure_mbar)
{
    HAL_StatusTypeDef st = stc31_write_arg(hi2c, addr, STC31_CMD_SET_RH,
                                           stc31_rh_to_input(rh_milli_pct));
    if (st != HAL_OK) return st;
    st = stc31_write_arg(hi2c, addr, STC31_CMD_SET_TEMPERATURE,
                         (uint16_t)stc31_temp_to_input(temp_milli_c));
    if (st != HAL_OK) return st;
    return stc31_write_arg(hi2c, addr, STC31_CMD_SET_PRESSURE, pressure_mbar);
}

HAL_StatusTypeDef stc31_start_measurement(I2C_HandleTypeDef *hi2c, uint8_t addr)
{
    return stc31_write_cmd(hi2c, addr, STC31_CMD_MEASURE);
}

HAL_StatusTypeDef stc31_read_ppm(I2C_HandleTypeDef *hi2c, uint8_t addr, int32_t *ppm)
{
    /* Reply is gas word + CRC, temperature word + CRC, reserved word + CRC (9 bytes).
       Only the first two words are read here; the read ends with NACK + STOP. */
    uint8_t rx[6];
    HAL_StatusTypeDef st = HAL_I2C_Master_Receive(hi2c, (uint16_t)(addr << 1), rx, 6,
                                                  STC31_I2C_TIMEOUT_MS);
    if (st != HAL_OK) return st;

    if (sensirion_crc8(&rx[0], 2) != rx[2]) return HAL_ERROR;   /* gas word only */

    uint16_t raw = (uint16_t)(((uint16_t)rx[0] << 8) | rx[1]);
    *ppm = stc31_raw_to_ppm(raw);
    return HAL_OK;
}

HAL_StatusTypeDef stc31_measure_blocking(I2C_HandleTypeDef *hi2c, uint8_t addr,
                                         int32_t rh_milli_pct, int32_t temp_milli_c,
                                         uint16_t pressure_mbar, int32_t *ppm)
{
    HAL_StatusTypeDef st = stc31_set_compensation(hi2c, addr, rh_milli_pct,
                                                  temp_milli_c, pressure_mbar);
    if (st != HAL_OK) return st;
    st = stc31_start_measurement(hi2c, addr);
    if (st != HAL_OK) return st;
    HAL_Delay(STC31_MEASURE_WAIT_MS);
    return stc31_read_ppm(hi2c, addr, ppm);
}
