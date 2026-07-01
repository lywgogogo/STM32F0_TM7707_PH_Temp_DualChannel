#include "calibration.h"
#include <string.h>

/* ================================================================
 *  Flash 存储布局
 *
 *  STM32F030x6: 32KB Flash, 每页1KB, 共32页
 *  最后一页(page 31) 起始地址: 0x08007C00
 *
 *  pH 校准数据存储在最后一页偏移 0~11 (12字节):
 *  ┌────────────┬──────────┬─────────────────────────┐
 *  │  偏移      │  大小    │  内容                   │
 *  ├────────────┼──────────┼─────────────────────────┤
 *  │  0         │  1字节   │  magic_ok (0xA5=有效)    │
 *  │  1         │  1字节   │  two_point_done          │
 *  │  2~3       │  2字节   │  cal_temp (int16, 0.1℃)  │
 *  │  4~7       │  4字节   │  slope (float, V/pH)     │
 *  │  8~11      │  4字节   │  zero_voltage (float,V)  │
 *  └────────────┴──────────┴─────────────────────────┘
 *
 *  注意: TempCal_Save() 会备份/恢复本区域(偏移0~11),
 *        因此温度校准保存时不会丢失pH校准数据。
 * ================================================================ */

#define FLASH_PAGE_SIZE       1024U
#define CAL_FLASH_ADDR        (0x08000000U + 32U * FLASH_PAGE_SIZE - FLASH_PAGE_SIZE)
#define PH_CAL_MAGIC_OK       0xA5U
#define PH_CAL_TWO_PT         0xA5U

/* ---- Flash 底层操作 ---- */

extern void FLASH_PageErase(uint32_t PageAddress);

static void Flash_ErasePage(uint32_t addr)
{
    HAL_FLASH_Unlock();
    FLASH_PageErase(addr);
    HAL_FLASH_Lock();
}

static void Flash_WriteWord(uint32_t addr, uint32_t data)
{
    HAL_FLASH_Unlock();
    HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr, data);
    HAL_FLASH_Lock();
}

/* ---- 全局校准实例 (默认值 = 理论值, 未校准) ---- */
PhCalData g_ph_cal = {
    .slope          = PH_SLOPE_NOMINAL_25C,
    .zero_voltage   = PH_SLOPE_NOMINAL_25C * (-7.0f),  /* pH=7对应0V的理想情况 */
    .cal_temp       = 25.0f,
    .two_point_done = 0,
    .magic_ok       = 0
};

/* ================================================================
 *  PhCal_Load — 从Flash加载pH校准数据
 * ================================================================ */
PhCalData PhCal_Load(void)
{
    PhCalData cal;
    memset(&cal, 0, sizeof(cal));

    uint8_t *p = (uint8_t *)CAL_FLASH_ADDR;

    cal.magic_ok = p[0];
    if (cal.magic_ok != PH_CAL_MAGIC_OK) {
        /* 未校准, 返回默认值 */
        cal.slope          = PH_SLOPE_NOMINAL_25C;
        cal.zero_voltage   = PH_SLOPE_NOMINAL_25C * (-7.0f);
        cal.cal_temp       = 25.0f;
        cal.two_point_done = 0;
        cal.magic_ok       = 0;
        return cal;
    }

    cal.two_point_done = p[1];

    /* cal_temp 存储为 int16_t, 单位 0.1℃ */
    {
        int16_t raw_temp;
        memcpy(&raw_temp, &p[2], sizeof(int16_t));
        cal.cal_temp = (float)raw_temp * 0.1f;
    }

    memcpy(&cal.slope,        &p[4], sizeof(float));
    memcpy(&cal.zero_voltage, &p[8], sizeof(float));

    return cal;
}

/* ================================================================
 *  PhCal_Save — 保存pH校准数据到Flash
 *
 *  注意: Flash按页擦除, 本函数会擦除最后一页
 *        温度校准数据(偏移16~31)需在此函数之前已读回并重新写入
 * ================================================================ */
void PhCal_Save(const PhCalData *cal)
{
    uint8_t  buf[12];
    uint8_t  temp_buf[16];
    uint8_t  *flash_base = (uint8_t *)CAL_FLASH_ADDR;
    uint32_t *w;
    int      i;

    memset(buf, 0, sizeof(buf));

    /* ---- 1. 备份温度校准数据 (偏移 16~31) ---- */
    memcpy(temp_buf, flash_base + 16, 16);

    /* ---- 2. 构建pH校准数据 (偏移 0~11) ---- */
    buf[0] = cal->magic_ok;
    buf[1] = cal->two_point_done;

    /* cal_temp 以 int16_t 存储, 单位 0.1℃ */
    {
        int16_t raw_temp = (int16_t)(cal->cal_temp * 10.0f + 0.5f);
        memcpy(&buf[2], &raw_temp, sizeof(int16_t));
    }

    memcpy(&buf[4], &cal->slope,        sizeof(float));
    memcpy(&buf[8], &cal->zero_voltage, sizeof(float));

    /* ---- 3. 擦除整页 ---- */
    Flash_ErasePage(CAL_FLASH_ADDR);

    /* ---- 4. 写回温度数据 (4 words, 偏移16~31) ---- */
    w = (uint32_t *)temp_buf;
    for (i = 0; i < 4; i++) {
        Flash_WriteWord(CAL_FLASH_ADDR + 16 + i * 4, w[i]);
    }

    /* ---- 5. 写pH校准数据 (3 words, 偏移0~11) ---- */
    w = (uint32_t *)buf;
    Flash_WriteWord(CAL_FLASH_ADDR + 0, w[0]);
    Flash_WriteWord(CAL_FLASH_ADDR + 4, w[1]);
    Flash_WriteWord(CAL_FLASH_ADDR + 8, w[2]);
}

/* ================================================================
 *  PhCal_Compute — 两点校准
 *
 *  已知: p1 = (pH1, V1)  缓冲液1的pH值和实测电压
 *        p2 = (pH2, V2)  缓冲液2的pH值和实测电压
 *
 *  线性关系: V = zero_voltage - slope * pH
 *    → slope      = -(V2 - V1) / (pH2 - pH1)
 *    → zero_voltage = V1 + slope * pH1
 *
 *  注意: pH升高 → 电压降低, 所以 slope 为负值
 *
 *  参数: cal_temp — 校准时的温度 (℃), 用于后续温度补偿
 * ================================================================ */
PhCalData PhCal_Compute(const PhCalPoint *p1, const PhCalPoint *p2, float cal_temp)
{
    PhCalData cal;
    memset(&cal, 0, sizeof(cal));

    float dpH = p2->ref_ph - p1->ref_ph;
    if (dpH == 0.0f) {
        cal.magic_ok = 0;
        return cal;
    }

    cal.slope        = -(p2->measured_voltage - p1->measured_voltage) / dpH;
    cal.zero_voltage = p1->measured_voltage + cal.slope * p1->ref_ph;
    cal.cal_temp     = cal_temp;
    cal.two_point_done = PH_CAL_TWO_PT;
    cal.magic_ok     = PH_CAL_MAGIC_OK;

    return cal;
}

/* ================================================================
 *  PhCal_QuickOffset — 单点快速偏移校准
 *
 *  只用一种缓冲液修正偏移, slope使用理论值(带温度修正)
 *
 *  已知: p = (pH_ref, V_measured)
 *        slope_nominal = -0.05916 * (T+273.15) / 298.15  (温度修正)
 *
 *  公式: zero_voltage = V_measured + slope_nominal * pH_ref
 * ================================================================ */
PhCalData PhCal_QuickOffset(const PhCalPoint *p, float cal_temp)
{
    PhCalData cal;
    memset(&cal, 0, sizeof(cal));

    /* Nernst 斜率温度修正: slope(T) = slope(25℃) * (T+273.15) / (25+273.15) */
    float slope_t = PH_SLOPE_NOMINAL_25C * (cal_temp + 273.15f) / 298.15f;

    cal.slope          = slope_t;
    cal.zero_voltage   = p->measured_voltage + slope_t * p->ref_ph;
    cal.cal_temp       = cal_temp;
    cal.two_point_done = 0;
    cal.magic_ok       = PH_CAL_MAGIC_OK;

    return cal;
}

/* ================================================================
 *  PhCal_Apply — 应用校准, 将电压转为pH值 (含温度补偿)
 *
 *  输入:
 *    voltage     — TM7707 CH1 测得的电压 (V)
 *    temperature — 当前溶液温度 (℃), 用于Nernst斜率补偿
 *    cal         — 校准数据
 *
 *  返回: pH值
 *
 *  温度补偿: slope(T) = slope(T_cal) * (T + 273.15) / (T_cal + 273.15)
 *
 *  公式: pH = (zero_voltage - V_measured) / slope(T)
 * ================================================================ */
float PhCal_Apply(float voltage, float temperature, const PhCalData *cal)
{
    float slope_t;

    if (cal->magic_ok != PH_CAL_MAGIC_OK) {
        /* 未校准, 使用默认参数 */
        slope_t = PH_SLOPE_NOMINAL_25C * (temperature + 273.15f) / 298.15f;
        return (PH_SLOPE_NOMINAL_25C * (-7.0f) - voltage) / slope_t;
    }

    /* 温度补偿: Nernst斜率与绝对温度成正比 */
    if (cal->cal_temp > 0.01f) {
        slope_t = cal->slope * (temperature + 273.15f) / (cal->cal_temp + 273.15f);
    } else {
        slope_t = cal->slope;
    }

    if (slope_t == 0.0f) {
        return 0.0f;
    }

    return (cal->zero_voltage - voltage) / slope_t;
}
