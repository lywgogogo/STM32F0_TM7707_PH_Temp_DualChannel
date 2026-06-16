#include "temperature.h"
#include "tm7707.h"
#include <math.h>

/* ================================================================
 *  内部辅助: 24位偏移二进制码 → 差分电压 (双极性)
 *  adc_code: TM7707_ReadData() 返回的 int32_t 值
 *  返回: 带符号的差分电压 (单位: V)
 * ================================================================ */
static float ADC_CodeToVoltage(int32_t adc_code)
{
    /* 取低24位作为偏移二进制原始码
       负值(int32) 转 uint32 后 &0xFFFFFF 可还原正确的24bit码
       例如: -8388608 = 0xFF800000 → &0xFFFFFF → 0x800000 (零点) */
    uint32_t raw24 = (uint32_t)adc_code & 0x00FFFFFF;

    /* Vin = Vref * (Code / 2^23 - 1) */
    return V_SUPPLY * ((float)raw24 / ADC_MID_CODE - 1.0f);
}

/* ================================================================
 *  TM7707_ReadVoltage  — 读取当前差分电压 (调试用)
 *  返回: AIN+ - AIN- 的电压值 (V), 含零准误差
 * ================================================================ */
float TM7707_ReadVoltage(void)
{
    int32_t code = TM7707_ReadData(TM7707_CH2);
    return ADC_CodeToVoltage(code);
}

/* ================================================================
 *  TM7707_ReadPT100Resistance  — 读取 PT100 电阻值
 *
 *  计算步骤:
 *    1. 读取 24-bit ADC 码, 转为双极性电压
 *    2. 取绝对值 (极性可能接反, 不影响阻值计算)
 *    3. 扣除零准误差 V_ZERO_OFFSET
 *    4. I = V_R2 / R2
 *    5. R_PT100 = (V_SUPPLY - V_R2) / I
 *               = R2 * (V_SUPPLY / V_R2 - 1)
 *
 *  返回: PT100 电阻值 (Ω), 异常时返回 0
 * ================================================================ */
float TM7707_ReadPT100Resistance(void)
{
    int32_t  adc_code;
    uint32_t raw24;
    float    v_r2_raw;
    float    v_r2;
    float    r_pt100;

    /* ---- 1. 读取 ADC ---- */
    adc_code = TM7707_ReadData(TM7707_CH2);

    /* ---- 2. 24位偏移二进制 → 差分电压 ---- */
    raw24    = (uint32_t)adc_code & 0x00FFFFFF;
    v_r2_raw = V_SUPPLY * ((float)raw24 / ADC_MID_CODE - 1.0f);

    /* ---- 3. 取绝对值 (忽略接线极性) ---- */
    if (v_r2_raw < 0.0f) {
        v_r2_raw = -v_r2_raw;
    }

    /* ---- 4. 扣除零准误差 ---- */
    v_r2 = v_r2_raw - V_ZERO_OFFSET;

    /* ---- 5. 安全防护: 修正后电压须为正 ---- */
    if (v_r2 <= 0.0f) {
        return 0.0f;
    }

    /* ---- 6. 分压公式: R_PT100 = R2 * (V_supply / V_R2 - 1) ---- */
    r_pt100 = R2 * (V_SUPPLY / v_r2 - 1.0f);

    return r_pt100;
}

/* ================================================================
 *  PT100_ResistanceToTemperature  — 电阻值转温度
 *
 *  t ≥  0℃: R = R0 * (1 + A*t + B*t²)
 *             → 二次方程精确解
 *  t <  0℃: R = R0 * (1 + A*t + B*t² + C*(t-100)*t³)
 *             此处用线性近似 (精度足够一般负温测量)
 *
 *  参数: resistance — PT100 电阻值 (Ω)
 *  返回: 温度 (℃)
 * ================================================================ */
float PT100_ResistanceToTemperature(float resistance)
{
    float ratio = resistance / PT100_R0;

    /* ---- t ≥ 0℃ (R ≥ 100Ω): 二次方程精确解 ---- */
    if (ratio >= 1.0f) {
        float disc = PT100_A * PT100_A
                   - 4.0f * PT100_B * (1.0f - ratio);
        if (disc < 0.0f) {
            disc = 0.0f;
        }
        return (-PT100_A + sqrtf(disc)) / (2.0f * PT100_B);
    }

    /* ---- t < 0℃: 线性近似 ---- */
    return (resistance - PT100_R0) / (PT100_R0 * PT100_A);
}

/* ================================================================
 *  adc_to_temp  — ADC 原始码直接转温度 (保留兼容旧接口)
 *
 *  建议改用: TM7707_ReadPT100Resistance() + PT100_ResistanceToTemperature()
 *  可以分步拿到电阻值和温度值, 便于调试
 * ================================================================ */
float adc_to_temp(uint32_t adc_code)
{
    int32_t  code   = (int32_t)adc_code;
    uint32_t raw24  = (uint32_t)code & 0x00FFFFFF;
    float    v_r2   = V_SUPPLY * ((float)raw24 / ADC_MID_CODE - 1.0f);
    float    resistance = PT100_R0;

    /* 与 TM7707_ReadPT100Resistance 相同的换算逻辑 */
    if (v_r2 < 0.0f) {
        v_r2 = -v_r2;
    }
    v_r2 -= V_ZERO_OFFSET;

    if (v_r2 > 0.0f) {
        resistance = R2 * (V_SUPPLY / v_r2 - 1.0f);
    }

    return PT100_ResistanceToTemperature(resistance);
}
