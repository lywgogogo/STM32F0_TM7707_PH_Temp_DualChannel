#include "ph.h"
#include "tm7707.h"
#include "usart.h"
#include "temp_calibration.h"
#include <stdio.h>
#include <string.h>

/* ---- TM7707双极性ADC参数 ---- */
#define ADC_MID_CODE     8388608.0f  /* 2^23, 偏移二进制零点 (0V)       */

extern UART_HandleTypeDef huart1;

/* ================================================================
 *  Ph_Init — 上电初始化, 从Flash加载pH校准数据
 * ================================================================ */
void Ph_Init(void)
{
    g_ph_cal = PhCal_Load();

    char msg[100];
    int  len;

    if (g_ph_cal.magic_ok != 0xA5) {
        len = sprintf(msg,
            "\r\n[PH CAL] Not calibrated, using defaults\r\n"
            "  slope=%.4fV/pH  zero_voltage=%.4fV\r\n",
            g_ph_cal.slope, g_ph_cal.zero_voltage);
    } else if (g_ph_cal.two_point_done == 0xA5) {
        len = sprintf(msg,
            "\r\n[PH CAL] 2-point calibration loaded\r\n"
            "  slope=%.5fV/pH  zero_voltage=%.5fV  cal_temp=%.1fC\r\n",
            g_ph_cal.slope, g_ph_cal.zero_voltage, g_ph_cal.cal_temp);
    } else {
        len = sprintf(msg,
            "\r\n[PH CAL] 1-point offset calibration loaded\r\n"
            "  slope=%.4fV/pH  zero_voltage=%.4fV\r\n",
            g_ph_cal.slope, g_ph_cal.zero_voltage);
    }
    HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
}

/* ================================================================
 *  Ph_ReadAndConvert — 完整CH1读取+pH转换
 *
 *  封装: 切换通道 → 等待DRDY → 读ADC → 转电压 → 校准 → 切回CH2
 *
 *  temperature: 当前溶液温度 (℃), 用于Nernst温度补偿
 *  voltage_out: 输出 CH1 差分电压 (V), 传NULL则不需要
 *  返回:        pH 值
 *
 *  调用前条件: TM7707正在转换CH2 (本函数会切到CH1再切回)
 * ================================================================ */
float Ph_ReadAndConvert(float temperature, float *voltage_out)
{
    int32_t  adc_raw;
    uint32_t raw24;
    float    voltage;

    /* ---- 1. 切换 TM7707 到 CH1 (双极性, Gain=1, Buffer ON) ---- */
    TM7707_WriteReg(TM7707_REG_SETUP, TM7707_CH1,
        TM7707_MD_NORMAL | TM7707_GAIN_1 | TM7707_BIPOLAR
        | TM7707_BUF_ON | TM7707_FSYNC_0);

    /* ---- 2. 等待 CH1 转换完成 ---- */
    TM7707_WaitDRDY();

    /* ---- 3. 读取 CH1 24-bit ADC 数据 ---- */
    adc_raw = TM7707_ReadData(TM7707_CH1);

    /* 等待 DRDY 恢复高电平 */
    while (TM7707_DRDY_READ() == GPIO_PIN_RESET);

    /* ---- 4. 偏移二进制 → 差分电压 ---- */
    raw24   = (uint32_t)adc_raw & 0x00FFFFFF;
    voltage = g_temp_cal.v_supply_eff * ((float)raw24 / ADC_MID_CODE - 1.0f);

    /* 输出原始电压 */
    if (voltage_out != NULL) {
        *voltage_out = voltage;
    }

    /* ---- 5. 切换回 CH2 (不读数据, 留给main循环读取) ---- */
    TM7707_WriteReg(TM7707_REG_SETUP, TM7707_CH2,
        TM7707_MD_NORMAL | TM7707_GAIN_1 | TM7707_BIPOLAR
        | TM7707_BUF_ON | TM7707_FSYNC_0);
    TM7707_WaitDRDY();
    /* DRDY低电平 = CH2转换完成, main循环会检测到并读取 */

    /* ---- 6. 应用pH校准 → 返回pH值 ---- */
    return PhCal_Apply(voltage, temperature, &g_ph_cal);
}

/* ================================================================
 *  Ph_ProcessUartChar — 处理串口pH校准指令
 *
 *  指令:
 *    'a'  — 记录pH校准点1 (pH 4.00 缓冲液)
 *    'b'  — 记录pH校准点2 (pH 6.86 缓冲液)
 *    'c'  — 记录pH校准点2 (pH 9.18 缓冲液, 替代 'b')
 *    'p'  — 保存两点校准
 *    'q'  — 快速单点偏移校准 (使用点1)
 *
 *  使用步骤:
 *    1. 探头放入pH4.00缓冲液 → 稳定后发 'a'
 *    2. 清洗, 放入pH6.86缓冲液 → 稳定后发 'b'
 *    3. 发 'p' 保存校准
 * ================================================================ */
void Ph_ProcessUartChar(uint8_t ch, float v_raw, float ph_current, float temperature)
{
    static PhCalPoint pt1 = {0};
    static PhCalPoint pt2 = {0};
    static uint8_t    has_pt1 = 0;
    static uint8_t    has_pt2 = 0;

    char msg[120];
    int  len;

    switch (ch) {
    case 'a':
        pt1.ref_ph           = PH_REF_4_00;
        pt1.measured_voltage = v_raw;
        has_pt1 = 1;

        len = sprintf(msg,
            "\r\n[PH CAL] Point 1 recorded (pH=%.2f)\r\n"
            "  Measured V=%.5fV  Current pH=%.2f  Temp=%.1fC\r\n",
            pt1.ref_ph, v_raw, ph_current, temperature);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    case 'b':
        pt2.ref_ph           = PH_REF_6_86;
        pt2.measured_voltage = v_raw;
        has_pt2 = 1;

        len = sprintf(msg,
            "\r\n[PH CAL] Point 2 recorded (pH=%.2f)\r\n"
            "  Measured V=%.5fV  Current pH=%.2f  Temp=%.1fC\r\n",
            pt2.ref_ph, v_raw, ph_current, temperature);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    case 'c':
        pt2.ref_ph           = PH_REF_9_18;
        pt2.measured_voltage = v_raw;
        has_pt2 = 1;

        len = sprintf(msg,
            "\r\n[PH CAL] Point 2 recorded (pH=%.2f)\r\n"
            "  Measured V=%.5fV  Current pH=%.2f  Temp=%.1fC\r\n",
            pt2.ref_ph, v_raw, ph_current, temperature);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    case 'p':
        if (!has_pt1 || !has_pt2) {
            len = sprintf(msg,
                "\r\n[PH CAL] Error: need 2 points first\r\n"
                "  Send 'a' for pH4.00, then 'b' (pH6.86) or 'c' (pH9.18)\r\n");
            HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
            return;
        }

        g_ph_cal = PhCal_Compute(&pt1, &pt2, temperature);
        if (g_ph_cal.magic_ok != 0xA5) {
            len = sprintf(msg,
                "\r\n[PH CAL] Computation failed! Check point data.\r\n");
            HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
            return;
        }

        PhCal_Save(&g_ph_cal);

        len = sprintf(msg,
            "\r\n[PH CAL] 2-point calibration done and saved!\r\n"
            "  slope        = %.5f V/pH  (nominal %.5f @25C)\r\n"
            "  zero_voltage = %.5f V\r\n"
            "  cal_temp     = %.1f C\r\n",
            g_ph_cal.slope, PH_SLOPE_NOMINAL_25C,
            g_ph_cal.zero_voltage, g_ph_cal.cal_temp);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    case 'q':
        if (!has_pt1) {
            len = sprintf(msg,
                "\r\n[PH CAL] Error: need point 1 first (send 'a')\r\n");
            HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
            return;
        }

        g_ph_cal = PhCal_QuickOffset(&pt1, temperature);
        PhCal_Save(&g_ph_cal);

        len = sprintf(msg,
            "\r\n[PH CAL] 1-point offset calibration done and saved!\r\n"
            "  slope        = %.5f V/pH (theoretical, temp-compensated)\r\n"
            "  zero_voltage = %.5f V\r\n"
            "  Note: offset only. For best accuracy use 2-point cal.\r\n",
            g_ph_cal.slope, g_ph_cal.zero_voltage);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
        break;

    default:
        break;
    }
}
