#include "chamber_selftest.h"
#include "sensirion_crc.h"
#include "tmp117.h"
#include "sht4x.h"
#include "stc31.h"

static int check(chamber_selftest_report_t report, const char *name,
                 int32_t got, int32_t expected)
{
    int pass = (got == expected);
    if (report) {
        report(name, got, expected, pass);
    }
    return pass ? 0 : 1;
}

int chamber_selftest_run(chamber_selftest_report_t report)
{
    int fails = 0;
    const uint8_t beef[2] = {0xBE, 0xEF};
    const uint8_t beee[2] = {0xBE, 0xEE};

    /* Sensirion CRC-8 (datasheet vector, a second vector, and the empty case) */
    fails += check(report, "crc8(BEEF)",  sensirion_crc8(beef, 2), 0x92);
    fails += check(report, "crc8(BEEE)",  sensirion_crc8(beee, 2), 0xA3);
    fails += check(report, "crc8(empty)", sensirion_crc8(beef, 0), 0xFF);

    /* TMP117: 0x0C80 = 25 C; 7.8125 mC per count; negative and reset values */
    fails += check(report, "tmp117(0x0C80)", tmp117_raw_to_mdeg(0x0C80), 25000);
    fails += check(report, "tmp117(0)",      tmp117_raw_to_mdeg(0), 0);
    fails += check(report, "tmp117(-128)",   tmp117_raw_to_mdeg(-128), -1000);
    fails += check(report, "tmp117(0x8000)", tmp117_raw_to_mdeg((int16_t)0x8000), -256000);

    /* SHT4x humidity, including both clamps and the exact edge just below 0 % */
    fails += check(report, "sht rh(0)",     sht4x_raw_to_mrh(0), 0);
    fails += check(report, "sht rh(3145)",  sht4x_raw_to_mrh(3145), 0);
    fails += check(report, "sht rh(20000)", sht4x_raw_to_mrh(20000), 32147);
    fails += check(report, "sht rh(32768)", sht4x_raw_to_mrh(32768), 56500);
    fails += check(report, "sht rh(65535)", sht4x_raw_to_mrh(65535), 100000);
    /* exact clamp edges: 3146 is the first raw value that is not negative,
       55573 is the last one below 100 %, 55574 the first one at 100 % */
    fails += check(report, "sht rh(3147)",  sht4x_raw_to_mrh(3147), 2);
    fails += check(report, "sht rh(55573)", sht4x_raw_to_mrh(55573), 99998);
    fails += check(report, "sht rh(55574)", sht4x_raw_to_mrh(55574), 100000);

    /* SHT4x temperature (unused by the current firmware, kept for completeness) */
    fails += check(report, "sht t(0)",     sht4x_raw_to_mdeg(0), -45000);
    fails += check(report, "sht t(32768)", sht4x_raw_to_mdeg(32768), 42501);
    fails += check(report, "sht t(65535)", sht4x_raw_to_mdeg(65535), 130000);

    /* STC31: raw to ppm (negative below 16384), and the compensation inputs */
    fails += check(report, "stc ppm(32768)", stc31_raw_to_ppm(32768), 500000);
    fails += check(report, "stc ppm(16384)", stc31_raw_to_ppm(16384), 0);
    fails += check(report, "stc ppm(17695)", stc31_raw_to_ppm(17695), 40008);
    fails += check(report, "stc ppm(0)",     stc31_raw_to_ppm(0), -500000);
    fails += check(report, "stc rh(50%)",    stc31_rh_to_input(50000), 32767);
    fails += check(report, "stc rh(100%)",   stc31_rh_to_input(100000), 65535);
    fails += check(report, "stc rh(-5%)",    stc31_rh_to_input(-5000), 0);
    fails += check(report, "stc t(25C)",     stc31_temp_to_input(25000), 5000);
    fails += check(report, "stc t(-10C)",    stc31_temp_to_input(-10000), -2000);

    return fails;
}
