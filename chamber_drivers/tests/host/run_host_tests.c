/* Host-side tests: run the real driver code on a PC against a fake I2C bus.
   Build and run from the repo root: see the README section "Run the tests on a PC".
   The expected CRC bytes below were computed independently (separate Python
   implementation), not by the code under test. */
#include <stdio.h>
#include <string.h>
#include "stm32l4xx_hal.h"
#include "chamber_selftest.h"
#include "sensirion_crc.h"
#include "tmp117.h"
#include "sht4x.h"
#include "stc31.h"

/* ---------------- fake bus ---------------- */
#define MAX_TX 16
static uint8_t  g_tx[MAX_TX][8];
static uint16_t g_txlen[MAX_TX];
static uint16_t g_txaddr[MAX_TX];
static int      g_txn;
static uint8_t  g_rx[32];
static uint8_t  g_mem_reg;
static uint32_t g_delay_ms;
static HAL_StatusTypeDef g_status = HAL_OK;

static void bus_reset(void)
{
    memset(g_tx, 0, sizeof g_tx);
    memset(g_txlen, 0, sizeof g_txlen);
    memset(g_txaddr, 0, sizeof g_txaddr);
    memset(g_rx, 0, sizeof g_rx);
    g_txn = 0;
    g_mem_reg = 0xFF;
    g_delay_ms = 0;
    g_status = HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t a, uint8_t *p,
                                          uint16_t n, uint32_t t)
{
    (void)h; (void)t;
    if (g_txn < MAX_TX) {
        g_txaddr[g_txn] = a;
        g_txlen[g_txn] = n;
        memcpy(g_tx[g_txn], p, n > 8 ? 8 : n);
    }
    g_txn++;
    return g_status;
}

HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *h, uint16_t a, uint8_t *p,
                                         uint16_t n, uint32_t t)
{
    (void)h; (void)a; (void)t;
    if (g_status != HAL_OK) return g_status;
    memcpy(p, g_rx, n);
    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t a, uint16_t reg,
                                   uint16_t sz, uint8_t *p, uint16_t n, uint32_t t)
{
    (void)h; (void)a; (void)sz; (void)t;
    g_mem_reg = (uint8_t)reg;
    if (g_status != HAL_OK) return g_status;
    memcpy(p, g_rx, n);
    return HAL_OK;
}

void HAL_Delay(uint32_t d) { g_delay_ms += d; }

/* ---------------- tiny test framework ---------------- */
static int g_fail;
static int g_checks;
#define EXPECT(cond, what) do { g_checks++; if (!(cond)) { g_fail++; \
    printf("FAIL: %s  (line %d)\n", what, __LINE__); } } while (0)

static int frame_is(int idx, const uint8_t *expect, uint16_t len, uint16_t addr_shifted)
{
    return g_txn > idx && g_txlen[idx] == len && g_txaddr[idx] == addr_shifted
        && memcmp(g_tx[idx], expect, len) == 0;
}

static void report(const char *name, int32_t got, int32_t expected, int pass)
{
    if (!pass) printf("FAIL: %s = %ld, expected %ld\n", name, (long)got, (long)expected);
}

int main(void)
{
    I2C_HandleTypeDef h = {0};

    /* ---- pure-function self-tests ---- */
    int f = chamber_selftest_run(report);
    EXPECT(f == 0, "chamber_selftest_run reports zero failures");

    /* ---- TMP117 ---- */
    {
        int32_t m = -1;
        bus_reset(); g_rx[0] = 0x0C; g_rx[1] = 0x80;
        EXPECT(tmp117_read_mdeg(&h, TMP117_ADDR_ADD0_GND, &m) == HAL_OK, "tmp117 read ok");
        EXPECT(m == 25000, "tmp117 0x0C80 -> 25000 mC");
        EXPECT(g_mem_reg == TMP117_REG_TEMP_RESULT, "tmp117 reads register 0x00");

        m = -1; bus_reset(); g_rx[0] = 0x80; g_rx[1] = 0x00;
        EXPECT(tmp117_read_mdeg(&h, 0x48, &m) == HAL_BUSY, "tmp117 reset value -> HAL_BUSY");
        EXPECT(m == -1, "tmp117 output untouched on not-ready");

        m = -1; bus_reset(); g_status = HAL_ERROR;
        EXPECT(tmp117_read_mdeg(&h, 0x49, &m) == HAL_ERROR, "tmp117 bus error is passed on");
        EXPECT(m == -1, "tmp117 output untouched on bus error");

        bus_reset(); g_rx[0] = 0x01; g_rx[1] = 0x17;
        EXPECT(tmp117_check_id(&h, 0x48) == HAL_OK, "tmp117 id 0x0117 ok");
        EXPECT(g_mem_reg == TMP117_REG_DEVICE_ID, "tmp117 id reads register 0x0F");
        bus_reset(); g_rx[0] = 0x11; g_rx[1] = 0x17;
        EXPECT(tmp117_check_id(&h, 0x48) == HAL_OK, "tmp117 id ignores revision bits");
        bus_reset(); g_rx[0] = 0x01; g_rx[1] = 0x18;
        EXPECT(tmp117_check_id(&h, 0x48) == HAL_ERROR, "tmp117 wrong id rejected");
    }

    /* ---- SHT4x ---- */
    {
        uint32_t serial = 0xDEADBEEF;
        /* Live bytes captured from a real SHT45: 0B D9 17 DA 78 EA */
        bus_reset();
        const uint8_t live[6] = {0x0B, 0xD9, 0x17, 0xDA, 0x78, 0xEA};
        memcpy(g_rx, live, 6);
        EXPECT(sht4x_read_serial(&h, SHT4X_ADDR_AD1B, &serial) == HAL_OK, "sht serial ok");
        EXPECT(serial == 0x0BD9DA78UL, "sht serial = 0x0BD9DA78");
        const uint8_t cmd89[1] = {0x89};
        EXPECT(frame_is(0, cmd89, 1, 0x44 << 1), "sht serial command 0x89 to 0x44<<1");

        serial = 0xDEADBEEF; bus_reset(); memcpy(g_rx, live, 6); g_rx[5] ^= 0x01;
        EXPECT(sht4x_read_serial(&h, 0x44, &serial) == HAL_ERROR, "sht serial bad CRC rejected");
        EXPECT(serial == 0xDEADBEEF, "sht serial output untouched on bad CRC");

        /* measurement: T word 0x6666 (CRC 93), RH word 0x8000 (CRC A2) */
        int32_t rh = -1; bus_reset();
        const uint8_t meas[6] = {0x66, 0x66, 0x93, 0x80, 0x00, 0xA2};
        memcpy(g_rx, meas, 6);
        EXPECT(sht4x_read_rh(&h, 0x44, &rh) == HAL_OK, "sht read_rh ok");
        EXPECT(rh == 56500, "sht raw 32768 -> 56500 m%RH");
        const uint8_t cmdFD[1] = {0xFD};
        EXPECT(frame_is(0, cmdFD, 1, 0x44 << 1), "sht measure command 0xFD");
        EXPECT(g_delay_ms >= 10, "sht waits at least 10 ms");

        rh = -1; bus_reset(); memcpy(g_rx, meas, 6); g_rx[5] ^= 0x01;
        EXPECT(sht4x_read_rh(&h, 0x44, &rh) == HAL_ERROR, "sht RH bad CRC rejected");
        EXPECT(rh == -1, "sht RH output untouched on bad CRC");
    }

    /* ---- STC31 ---- */
    {
        uint32_t product = 0xDEADBEEF; uint8_t serial[8] = {0};
        bus_reset();
        /* product 0x0801 0304, serial "ABCDEFGH"; CRCs computed independently */
        const uint8_t id[18] = {0x08,0x01,0x87, 0x03,0x04,0x68,
                                0x41,0x42,0xA3, 0x43,0x44,0xDC,
                                0x45,0x46,0xE4, 0x47,0x48,0x22};
        memcpy(g_rx, id, 18);
        EXPECT(stc31_read_product_id(&h, STC31_ADDR_DEFAULT, &product, serial) == HAL_OK,
               "stc31 product id ok");
        EXPECT(product == 0x08010304UL, "stc31 product = 0x08010304");
        EXPECT(memcmp(serial, "ABCDEFGH", 8) == 0, "stc31 serial = ABCDEFGH");
        const uint8_t c1[2] = {0x36, 0x7C}, c2[2] = {0xE1, 0x02};
        EXPECT(frame_is(0, c1, 2, 0x29 << 1), "stc31 id command 1 = 0x367C");
        EXPECT(frame_is(1, c2, 2, 0x29 << 1), "stc31 id command 2 = 0xE102");
        EXPECT(g_txn == 2, "stc31 id uses two separate writes");

        bus_reset(); memcpy(g_rx, id, 18);
        EXPECT(stc31_check_product(&h, 0x29) == HAL_OK, "stc31 check_product ok");
        /* Different revision byte (low 8 bits of the product number). The frame needs a
           valid CRC, so it is built with the driver's CRC function, which the checks
           above already verified against independently computed values. */
        bus_reset(); memcpy(g_rx, id, 18); g_rx[4] = 0x05;
        g_rx[5] = sensirion_crc8(&g_rx[3], 2);
        EXPECT(stc31_check_product(&h, 0x29) == HAL_OK, "stc31 ignores revision byte");

        product = 0xDEADBEEF; memset(serial, 0, 8);
        bus_reset(); memcpy(g_rx, id, 18); g_rx[17] ^= 0x01;
        EXPECT(stc31_read_product_id(&h, 0x29, &product, serial) == HAL_ERROR,
               "stc31 id: bad CRC in last word rejected");
        EXPECT(product == 0xDEADBEEF, "stc31 id: outputs untouched on bad CRC");

        /* compensation frames: RH 50% -> 0x7FFF, T 25 C -> 0x1388, P 1013 -> 0x03F5 */
        bus_reset();
        EXPECT(stc31_set_compensation(&h, 0x29, 50000, 25000, 1013) == HAL_OK,
               "stc31 set_compensation ok");
        const uint8_t frh[5] = {0x36, 0x24, 0x7F, 0xFF, 0x8F};
        const uint8_t ftp[5] = {0x36, 0x1E, 0x13, 0x88, 0x01};
        const uint8_t fpr[5] = {0x36, 0x2F, 0x03, 0xF5, 0xDB};
        EXPECT(frame_is(0, frh, 5, 0x29 << 1), "stc31 RH frame");
        EXPECT(frame_is(1, ftp, 5, 0x29 << 1), "stc31 temperature frame");
        EXPECT(frame_is(2, fpr, 5, 0x29 << 1), "stc31 pressure frame");

        bus_reset();
        EXPECT(stc31_set_mode(&h, 0x29, STC31_MODE_CO2_IN_AIR_0_100) == HAL_OK, "stc31 set_mode ok");
        const uint8_t fmode[5] = {0x36, 0x15, 0x00, 0x11, 0xF3};
        EXPECT(frame_is(0, fmode, 5, 0x29 << 1), "stc31 mode frame 0x3615 0x0011");

        bus_reset();
        EXPECT(stc31_start_measurement(&h, 0x29) == HAL_OK, "stc31 start ok");
        const uint8_t fmeas[2] = {0x36, 0x39};
        EXPECT(frame_is(0, fmeas, 2, 0x29 << 1), "stc31 measure frame 0x3639");

        /* reply: gas word 17695 (0x451F, CRC 12), temperature word 0x1234 (CRC 37) */
        int32_t ppm = -1; bus_reset();
        const uint8_t rep[6] = {0x45, 0x1F, 0x12, 0x12, 0x34, 0x37};
        memcpy(g_rx, rep, 6);
        EXPECT(stc31_read_ppm(&h, 0x29, &ppm) == HAL_OK, "stc31 read_ppm ok");
        EXPECT(ppm == 40008, "stc31 raw 17695 -> 40008 ppm");

        ppm = -1; bus_reset(); memcpy(g_rx, rep, 6); g_rx[2] ^= 0x01;
        EXPECT(stc31_read_ppm(&h, 0x29, &ppm) == HAL_ERROR, "stc31 gas word bad CRC rejected");
        EXPECT(ppm == -1, "stc31 ppm untouched on bad CRC");

        /* blocking helper: 3 compensation writes + start, 120 ms wait, then the read */
        ppm = -1; bus_reset(); memcpy(g_rx, rep, 6);
        EXPECT(stc31_measure_blocking(&h, 0x29, 50000, 25000, 1013, &ppm) == HAL_OK,
               "stc31 measure_blocking ok");
        EXPECT(ppm == 40008, "stc31 measure_blocking result");
        EXPECT(g_txn == 4, "stc31 measure_blocking sends 4 frames");
        EXPECT(g_delay_ms >= 110, "stc31 measure_blocking waits at least 110 ms");

        /* bus error on the first compensation write stops everything */
        ppm = -1; bus_reset(); g_status = HAL_ERROR;
        EXPECT(stc31_measure_blocking(&h, 0x29, 50000, 25000, 1013, &ppm) == HAL_ERROR,
               "stc31 error propagates");
        EXPECT(g_txn == 1, "stc31 stops after the first failed write");
    }

    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
