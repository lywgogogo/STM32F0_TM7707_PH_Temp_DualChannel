#ifndef __PH_H
#define __PH_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f0xx_hal.h"
#include "calibration.h"

/* ================================================================
 *  pH 测量模块
 *
 *  pH探头连接 TM7707 CH1, 双极性模式, Gain=1
 *  TM7707 Vref = 2.5V (ratiometric), 与温度通道共用基准
 *
 *  Ph_ReadAndConvert() 封装完整流程:
 *    1. 切换 TM7707 到 CH1 (双极性)
 *    2. 等待 DRDY 转换完成
 *    3. 读取 24-bit ADC → 差分电压
 *    4. 应用 pH 校准 → pH 值 (含温度补偿)
 *    5. 切换回 CH2
 * ================================================================ */

/* ---- 初始化 ---- */
void  Ph_Init(void);

/* ---- 读取CH1并转为pH (封装通道切换+ADC读取+校准) ----
   temperature: 当前溶液温度 (℃)
   voltage_out: 输出CH1原始差分电压 (V), 可为NULL
   返回: pH值                                                */
float Ph_ReadAndConvert(float temperature, float *voltage_out);

/* ---- 处理串口pH校准指令 ----
   ch:        接收到的字符
   v_raw:     CH1原始电压 (V), 用于记录校准点
   ph_current: 当前pH值 (仅供参考)
   temperature: 当前温度 (℃), 记录校准温度               */
void  Ph_ProcessUartChar(uint8_t ch, float v_raw, float ph_current, float temperature);

#ifdef __cplusplus
}
#endif

#endif /* __PH_H */
