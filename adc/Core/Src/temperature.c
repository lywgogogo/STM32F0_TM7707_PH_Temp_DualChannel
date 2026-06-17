#include "temperature.h"
#include "tm7707.h"
#include "usart.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ================================================================
 *  内部辅助: 24位偏移二进制码 → 差分电压 (双极性)
 *  adc_code: TM7707_ReadData() 返回的 int32_t 值
 *  返回: 带符号的差分电压 (单位: V)
 *
 *  使用校准后的 V_supply 做 Vref (ratiometric 测量)
 * ================================================================ */
static float ADC_CodeToVoltage(int32_t adc_code)
{
    uint32_t raw24 = (uint32_t)adc_code & 0x00FFFFFF;
    return g_temp_cal.v_supply_eff * ((float)raw24 / ADC_MID_CODE - 1.0f);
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
 *    3. 调用 TempCal_ApplyResistance 应用校准 (自动处理偏移/增益)
 *
 *  返回: PT100 电阻值 (Ω), 异常时返回 0
 * ================================================================ */
float TM7707_ReadPT100Resistance(void)
{
    int32_t  adc_code;
    uint32_t raw24;
    float    v_r2_raw;

    /* ---- 1. 读取 ADC ---- */
    adc_code = TM7707_ReadData(TM7707_CH2);

    /* ---- 2. 24位偏移二进制 → 差分电压 ---- */
    raw24    = (uint32_t)adc_code & 0x00FFFFFF;
    v_r2_raw = g_temp_cal.v_supply_eff * ((float)raw24 / ADC_MID_CODE - 1.0f);

    /* ---- 3. 取绝对值 (忽略接线极性) ---- */
    if (v_r2_raw < 0.0f) {
        v_r2_raw = -v_r2_raw;
    }

    /* ---- 4. 应用校准 → PT100 阻值 ---- */
    return TempCal_ApplyResistance(v_r2_raw, &g_temp_cal);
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
 * ================================================================ */
float adc_to_temp(uint32_t adc_code)
{
    int32_t  code  = (int32_t)adc_code;
    uint32_t raw24 = (uint32_t)code & 0x00FFFFFF;
    float    v_r2  = g_temp_cal.v_supply_eff * ((float)raw24 / ADC_MID_CODE - 1.0f);

    if (v_r2 < 0.0f) {
        v_r2 = -v_r2;
    }

    float resistance = TempCal_ApplyResistance(v_r2, &g_temp_cal);
    return PT100_ResistanceToTemperature(resistance);
}

/* ================================================================
 *  TempCal_Init — 上电初始化, 从Flash加载校准数据
 * ================================================================ */
void TempCal_Init(void)
{
    g_temp_cal = TempCal_Load();

    /* Output calibration status via UART */
    char msg[80];
    int len;
    if (g_temp_cal.magic_ok != 0xA5) {
        len = sprintf(msg,
            "\r\n[TEMP CAL] Not calibrated, using defaults\r\n"
            "  V_supply=%.3fV  R2=%.1fohm  V_offset=%.4fV\r\n",
            g_temp_cal.v_supply_eff, g_temp_cal.r2_eff, g_temp_cal.v_offset);
    } else if (g_temp_cal.two_point_done == 0xA5) {
        len = sprintf(msg,
            "\r\n[TEMP CAL] 2-point calibration loaded\r\n"
            "  V_supply=%.4fV  R2=%.3fohm\r\n",
            g_temp_cal.v_supply_eff, g_temp_cal.r2_eff);
    } else {
        len = sprintf(msg,
            "\r\n[TEMP CAL] 1-point offset calibration loaded\r\n"
            "  V_offset=%.4fV\r\n",
            g_temp_cal.v_offset);
    }
    HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
}

/* ================================================================
 *  TempCal_ProcessUartChar — 处理串口校准指令
 *
 *  指令:
 *    '1'  — 记录校准点1 (0℃ 冰水混合物)
 *    '2'  — 记录校准点2 (100℃ 沸水)
 *    's'  — 保存两点校准
 *    'o'  — 快速单点偏移校准 (使用点1)
 *
 *  使用前: 把探头放入标准液中, 等读数稳定, 再发送指令
 * ================================================================ */
void TempCal_ProcessUartChar(uint8_t ch, float v_r2_raw, float r_current, float t_current)
{
    static TempCalPoint pt1 = {0};
    static TempCalPoint pt2 = {0};
    static uint8_t      has_pt1 = 0;
    static uint8_t      has_pt2 = 0;

    char    msg[120];
    int     len;

    switch (ch) {
    case '1':
        /* Record point 1 (0 degC ice water) */
        pt1.ref_resistance   = CAL_REF_R_0C;
        pt1.measured_voltage = v_r2_raw;
        has_pt1 = 1;

        len = sprintf(msg,
            "\r\n[CAL] Point 1 recorded (0 degC)\r\n"
            "  Ref R=%.2fohm  Measured V=%.5fV  Current T=%.2fC  Current R=%.3fohm\r\n",
            pt1.ref_resistance, v_r2_raw, t_current, r_current);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    case '2':
        /* Record point 2 (100 degC boiling water) */
        pt2.ref_resistance   = CAL_REF_R_100C;
        pt2.measured_voltage = v_r2_raw;
        has_pt2 = 1;

        len = sprintf(msg,
            "\r\n[CAL] Point 2 recorded (100 degC)\r\n"
            "  Ref R=%.2fohm  Measured V=%.5fV  Current T=%.2fC  Current R=%.3fohm\r\n",
            pt2.ref_resistance, v_r2_raw, t_current, r_current);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    case 's':
        /* Execute 2-point calibration and save */
        if (!has_pt1 || !has_pt2) {
            len = sprintf(msg,
                "\r\n[CAL] Error: need 2 points first (send '1' and '2')\r\n");
            HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
            return;
        }

        g_temp_cal = TempCal_Compute(&pt1, &pt2);
        if (g_temp_cal.magic_ok != 0xA5) {
            len = sprintf(msg,
                "\r\n[CAL] Computation failed! Check point data.\r\n");
            HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
            return;
        }

        TempCal_Save(&g_temp_cal);

        len = sprintf(msg,
            "\r\n[CAL] 2-point cal done and saved!\r\n"
            "  V_supply_eff = %.5f V  (nominal 2.50000V)\r\n"
            "  R2_eff       = %.4f ohm  (nominal 510.000ohm)\r\n",
            g_temp_cal.v_supply_eff, g_temp_cal.r2_eff);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    case 'o':
        /* Quick 1-point offset calibration (uses point 1 only) */
        if (!has_pt1) {
            len = sprintf(msg,
                "\r\n[CAL] Error: need point 1 first (send '1')\r\n");
            HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
            return;
        }

        g_temp_cal = TempCal_QuickOffset(&pt1);
        TempCal_Save(&g_temp_cal);

        len = sprintf(msg,
            "\r\n[CAL] 1-point offset cal done and saved!\r\n"
            "  V_offset = %.5f V  (was 0.17500V default)\r\n"
            "  Note: offset only, gain error may remain at high temp\r\n",
            g_temp_cal.v_offset);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    default:
        break;
    }
}
