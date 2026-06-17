#ifndef __TEMP_CALIBRATION_H
#define __TEMP_CALIBRATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f0xx_hal.h"

/* ================================================================
 *  温度测量电路校准模块
 *
 *  电路拓扑: 2.5V → R2(510Ω) → PT100 → GND
 *  TM7707 测量 R2 两端电压, Vref = V_supply (ratiometric)
 *
 *  校准目的: 消除 R2 公差、2.5V基准公差、ADC零漂
 *
 *  两种模式:
 *    1. 两点校准 (推荐): 用0℃+100℃两个标准点, 算出真实的V_supply和R2
 *    2. 单点偏移 (快速): 只用一个点调整V_ZERO_OFFSET
 * ================================================================ */

/* ---- 标准参考阻值 (可按实际PT100修改) ---- */
#define CAL_REF_R_0C      103.2f      /*  0℃: PT100 实际阻值 (万用表实测) */
#define CAL_REF_R_100C    138.51f     /* 100℃: PT100 标准阻值           */

/* ---- 校准数据结构 ---- */
typedef struct {
    float   v_supply_eff;   /* 有效激励电压 (标称2.5V)                 */
    float   r2_eff;         /* 有效参考电阻 (标称510Ω)                 */
    float   v_offset;       /* 零准误差补偿 (V), 单点校准时使用        */
    uint8_t two_point_done; /* 0xA5 = 已完成两点校准                   */
    uint8_t magic_ok;       /* 0xA5 = 至少完成单点校准, 数据有效       */
} TempCalData;

/* ---- 校准点: 已知阻值 + 此时测得的原始电压(未经偏移修正) ---- */
typedef struct {
    float ref_resistance;    /* 该温度下PT100的标准阻值 (Ω)            */
    float measured_voltage;  /* ADC码转换后的原始差分电压 (V)          */
} TempCalPoint;

/* ---- 从Flash加载校准数据 ---- */
TempCalData TempCal_Load(void);

/* ---- 保存校准数据到Flash ---- */
void        TempCal_Save(const TempCalData *cal);

/* ---- 两点校准: 用两个标准温度点计算真实电路参数 ----
   公式:
     V = v1*v2*(R1-R2) / (R1*v1 - R2*v2)
     R2_eff = R1*v1 / (V - v1)
   其中 R1/R2 = 标准PT100阻值, v1/v2 = 测得的原始电压         */
TempCalData TempCal_Compute(const TempCalPoint *p1, const TempCalPoint *p2);

/* ---- 单点快速偏移校准: 只修正V_ZERO_OFFSET ----
   offset = v_raw - V_nominal * R2_nominal / (R_ref + R2_nominal)   */
TempCalData TempCal_QuickOffset(const TempCalPoint *p);

/* ---- 应用校准: 输入原始电压, 返回校准后的PT100阻值 ---- */
float TempCal_ApplyResistance(float v_r2_raw, const TempCalData *cal);

/* ---- 全局校准实例 (temperature.c 使用) ---- */
extern TempCalData g_temp_cal;

#ifdef __cplusplus
}
#endif

#endif /* __TEMP_CALIBRATION_H */
