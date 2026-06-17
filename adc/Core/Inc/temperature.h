#ifndef __TEMPERATURE_H
#define __TEMPERATURE_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f0xx_hal.h"
#include "temp_calibration.h"

/* ================================================================
 *  电路参数 (默认值, 校准后自动覆盖)
 *  电路拓扑: 2.5V → R2(510Ω) → PT100 → GND
 *  TM7707 测量 R2 两端压差 (AIN+ - AIN-), 双极性模式
 * ================================================================ */
#define V_SUPPLY         2.5f        /* 激励电压 (同时也是 TM7707 的 Vref) */
#define R2               510.0f      /* 参考电阻 510Ω                     */
#define V_ZERO_OFFSET    0.17144f    /* 零准误差补偿 (0℃单点校准值)       */

/* ---- TM7707 双极性偏移二进制参数 ---- */
#define ADC_BITS         24
#define ADC_MID_CODE     8388608.0f  /* 2^23, 偏移二进制零点 (0V)          */

/* ---- PT100 Callendar-Van Dusen 分度表系数 ---- */
#define PT100_R0         103.2f      /* 0℃ 传感器实际阻值 (万用表实测)      */
#define PT100_A          3.9083e-3f  /* 一次项系数                         */
#define PT100_B          -5.775e-7f  /* 二次项系数                         */
#define PT100_C          -4.183e-12f /* 三次项系数 (<0℃时使用)             */

/* ---- 函数声明 ---- */
float TM7707_ReadVoltage(void);
float TM7707_ReadPT100Resistance(void);
float PT100_ResistanceToTemperature(float resistance);
float adc_to_temp(uint32_t adc_code);

/* ---- 校准相关 ---- */
void TempCal_Init(void);   /* 上电时调用, 从Flash加载校准数据 */
void TempCal_ProcessUartChar(uint8_t ch, float v_r2_raw, float r_current, float t_current);
/* 处理串口校准指令, v_raw/当前阻值/当前温度由调用者传入以避免重复读ADC */

#ifdef __cplusplus
}
#endif

#endif /* __TEMPERATURE_H */
