#include "temp_calibration.h"
#include <string.h>

/* ================================================================
 *  Flash 存储布局
 *
 *  STM32F030x6: 32KB Flash, 每页1KB, 共32页
 *  最后一页(page 31) 起始地址: 0x08007C00
 *
 *  ┌────────────┬──────────┬─────────────────────────┐
 *  │  偏移      │  大小    │  内容                   │
 *  ├────────────┼──────────┼─────────────────────────┤
 *  │  0 ~ 11    │  12字节  │  pH 校准 (calibration.c)│
 *  │  16        │  1字节   │  magic_ok (0xA5=有效)    │
 *  │  17        │  1字节   │  two_point_done          │
 *  │  18~19     │  2字节   │  保留                    │
 *  │  20~23     │  4字节   │  v_supply_eff (float)    │
 *  │  24~27     │  4字节   │  r2_eff (float)          │
 *  │  28~31     │  4字节   │  v_offset (float)        │
 *  └────────────┴──────────┴─────────────────────────┘
 * ================================================================ */

#define CAL_FLASH_ADDR        (0x08000000U + 32U * FLASH_PAGE_SIZE - FLASH_PAGE_SIZE)

extern void FLASH_PageErase(uint32_t PageAddress);
#define TEMP_CAL_OFFSET       16            /* 在最后一页中的偏移 */
#define TEMP_CAL_MAGIC_OK     0xA5U
#define TEMP_CAL_TWO_PT       0xA5U

/* ---- Flash 底层操作 ---- */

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

/* ---- 全局校准实例 (默认值 = 标称值) ---- */
TempCalData g_temp_cal = {
    .v_supply_eff   = 2.5f,
    .r2_eff         = 510.0f,
    .v_offset       = 0.17144f,
    .two_point_done = 0,
    .magic_ok       = 0
};

/* ================================================================
 *  TempCal_Load — 从Flash加载温度校准数据
 * ================================================================ */
TempCalData TempCal_Load(void)
{
    TempCalData cal;
    memset(&cal, 0, sizeof(cal));

    uint8_t *p = (uint8_t *)(CAL_FLASH_ADDR + TEMP_CAL_OFFSET);

    cal.magic_ok = p[0];
    if (cal.magic_ok != TEMP_CAL_MAGIC_OK) {
        /* 未校准, 返回默认值 */
        cal.v_supply_eff   = 2.5f;
        cal.r2_eff         = 510.0f;
        cal.v_offset       = 0.17144f;
        cal.two_point_done = 0;
        cal.magic_ok       = 0;
        return cal;
    }

    cal.two_point_done = p[1];

    memcpy(&cal.v_supply_eff, &p[4],  sizeof(float));
    memcpy(&cal.r2_eff,       &p[8],  sizeof(float));
    memcpy(&cal.v_offset,     &p[12], sizeof(float));

    return cal;
}

/* ================================================================
 *  TempCal_Save — 保存温度校准数据到Flash
 *
 *  注意: Flash按页擦除, 本函数会擦除最后一页
 *        pH校准数据(偏移0~11)需在此函数之前已读回并重新写入
 * ================================================================ */
void TempCal_Save(const TempCalData *cal)
{
    uint8_t  buf[16];
    uint8_t  ph_buf[12];
    uint8_t  *flash_base = (uint8_t *)CAL_FLASH_ADDR;
    uint32_t *w;
    int      i;

    memset(buf, 0, sizeof(buf));

    /* ---- 1. 备份 pH 校准数据 (偏移 0~11) ---- */
    memcpy(ph_buf, flash_base, 12);

    /* ---- 2. 构建温度校准数据 (偏移 16~31) ---- */
    buf[0] = cal->magic_ok;
    buf[1] = cal->two_point_done;
    /* buf[2], buf[3] 保留 */
    memcpy(&buf[4],  &cal->v_supply_eff, sizeof(float));
    memcpy(&buf[8],  &cal->r2_eff,       sizeof(float));
    memcpy(&buf[12], &cal->v_offset,     sizeof(float));

    /* ---- 3. 擦除整页 ---- */
    Flash_ErasePage(CAL_FLASH_ADDR);

    /* ---- 4. 写回 pH 数据 (3 words) ---- */
    w = (uint32_t *)ph_buf;
    Flash_WriteWord(CAL_FLASH_ADDR + 0, w[0]);
    Flash_WriteWord(CAL_FLASH_ADDR + 4, w[1]);
    Flash_WriteWord(CAL_FLASH_ADDR + 8, w[2]);

    /* ---- 5. 写温度校准数据 (4 words, 偏移16~31) ---- */
    w = (uint32_t *)buf;
    for (i = 0; i < 4; i++) {
        Flash_WriteWord(CAL_FLASH_ADDR + TEMP_CAL_OFFSET + i * 4, w[i]);
    }
}

/* ================================================================
 *  TempCal_Compute — 两点校准
 *
 *  已知: p1 = (R1, v1)  0℃时标准阻值和实测电压
 *        p2 = (R2, v2)  100℃时标准阻值和实测电压
 *
 *  分压公式: R_PT100 = R2_eff × (V_supply / v_r2 - 1)
 *
 *  推导 (详见 CLAUDE.md §8.5):
 *    V_supply_eff = v1·v2·(R1-R2) / (R1·v1 - R2·v2)
 *    R2_eff       = R1·v1 / (V_supply_eff - v1)
 * ================================================================ */
TempCalData TempCal_Compute(const TempCalPoint *p1, const TempCalPoint *p2)
{
    TempCalData cal;
    memset(&cal, 0, sizeof(cal));

    float R1 = p1->ref_resistance;
    float R2 = p2->ref_resistance;
    float v1 = p1->measured_voltage;
    float v2 = p2->measured_voltage;

    float denom = R1 * v1 - R2 * v2;
    if (denom == 0.0f || v1 <= 0.0f || v2 <= 0.0f) {
        cal.magic_ok = 0;
        return cal;
    }

    cal.v_supply_eff = v1 * v2 * (R1 - R2) / denom;
    cal.r2_eff       = R1 * v1 / (cal.v_supply_eff - v1);
    cal.v_offset     = 0.0f;              /* 两点校准后不再需要偏移 */
    cal.two_point_done = TEMP_CAL_TWO_PT;
    cal.magic_ok     = TEMP_CAL_MAGIC_OK;

    return cal;
}

/* ================================================================
 *  TempCal_QuickOffset — 单点快速偏移校准
 *
 *  只修正 V_ZERO_OFFSET, 让当前点读数正确
 *  V_supply 和 R2 保持标称值不变
 *
 *  公式推导:
 *    R_ref = R2_nominal × (V_nominal / (v_raw - offset) - 1)
 *    → offset = v_raw - V_nominal × R2_nominal / (R_ref + R2_nominal)
 * ================================================================ */
TempCalData TempCal_QuickOffset(const TempCalPoint *p)
{
    TempCalData cal;
    memset(&cal, 0, sizeof(cal));

    float v_raw = p->measured_voltage;
    float R_ref = p->ref_resistance;

    if (v_raw <= 0.0f || R_ref <= 0.0f) {
        cal.magic_ok = 0;
        return cal;
    }

    /* 用标称值计算理论电压, 差值即为偏移 */
    float v_expected = 2.5f * 510.0f / (R_ref + 510.0f);
    cal.v_supply_eff   = 2.5f;
    cal.r2_eff         = 510.0f;
    cal.v_offset       = v_raw - v_expected;
    cal.two_point_done = 0;
    cal.magic_ok       = TEMP_CAL_MAGIC_OK;

    return cal;
}

/* ================================================================
 *  TempCal_ApplyResistance — 应用校准计算PT100阻值
 *
 *  输入: v_r2_raw — ADC码转换后的原始电压 (V), 未经任何修正
 *  返回: PT100 阻值 (Ω)
 *
 *  两点校准: R = r2_eff × (v_supply_eff / v_r2_raw - 1)
 *  单点校准: R = r2_eff × (v_supply_eff / (v_r2_raw - v_offset) - 1)
 * ================================================================ */
float TempCal_ApplyResistance(float v_r2_raw, const TempCalData *cal)
{
    float v_corrected;

    if (cal->magic_ok != TEMP_CAL_MAGIC_OK) {
        /* 未校准, 使用默认偏移 */
        v_corrected = v_r2_raw - 0.17144f;
    } else if (cal->two_point_done == TEMP_CAL_TWO_PT) {
        /* 两点校准: 直接用原始电压 (增益和偏移已被R2_eff/V_supply_eff吸收) */
        v_corrected = v_r2_raw;
    } else {
        /* 单点校准: 只修正偏移 */
        v_corrected = v_r2_raw - cal->v_offset;
    }

    if (v_corrected <= 0.0f) {
        return 0.0f;
    }

    return cal->r2_eff * (cal->v_supply_eff / v_corrected - 1.0f);
}
