#ifndef __CALIBRATION_H
#define __CALIBRATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f0xx_hal.h"

/* ================================================================
 *  pH测量电路校准模块 (两点校准)
 *
 *  pH探头连接 TM7707 CH1, 输出电压与pH呈线性关系 (Nernst方程)
 *
 *  校准目的: 确定实际斜率和零电位, 消除探头老化/个体差异
 *
 *  两种模式:
 *    1. 两点校准 (推荐): 用pH4.00和pH6.86两个标准缓冲液
 *                         计算真实斜率和零电位
 *    2. 单点校准 (快速): 只用一种缓冲液修正偏移,
 *                         斜率使用标称值 -0.05916 V/pH @25℃
 *
 *  Nernst方程: E = E0 - slope * pH
 *    pH = (zero_voltage - V_measured) / slope
 *    其中 slope ≈ 0.05916 V/pH @25℃ (理论值, 实际由校准确定)
 *
 *  温度补偿:
 *    slope(T) = slope(T_cal) * (T + 273.15) / (T_cal + 273.15)
 * ================================================================ */

/* ---- 常用标准缓冲液pH值 (可按实际使用的缓冲液修改) ---- */
#define PH_REF_4_00     4.00f
#define PH_REF_6_86     6.86f
#define PH_REF_9_18     9.18f

/* ---- 25℃时Nernst理论斜率 (V/pH) ---- */
#define PH_SLOPE_NOMINAL_25C    (-0.05916f)

/* ---- 校准数据结构 ---- */
typedef struct {
    float   slope;           /* V/pH, 25℃时理想值约 -0.05916              */
    float   zero_voltage;    /* pH=0时的电压 (V), 由校准推算                */
    float   cal_temp;        /* 校准时的温度 (℃), 用于温度补偿              */
    uint8_t two_point_done;  /* 0xA5 = 已完成两点校准                      */
    uint8_t magic_ok;        /* 0xA5 = 校准数据有效                        */
} PhCalData;

/* ---- 校准点: 缓冲液pH值 + 此时测得的电压 ---- */
typedef struct {
    float ref_ph;            /* 缓冲液标准pH值                             */
    float measured_voltage;  /* 此时TM7707 CH1测得的电压 (V)               */
} PhCalPoint;

/* ---- 从Flash加载校准数据 ---- */
PhCalData PhCal_Load(void);

/* ---- 保存校准数据到Flash ---- */
void      PhCal_Save(const PhCalData *cal);

/* ---- 两点校准: 用两个标准缓冲液计算斜率和零电位 ---- */
PhCalData PhCal_Compute(const PhCalPoint *p1, const PhCalPoint *p2, float cal_temp);

/* ---- 单点快速偏移校准: 只修正zero_voltage, slope用理论值 ---- */
PhCalData PhCal_QuickOffset(const PhCalPoint *p, float cal_temp);

/* ---- 应用校准: 输入电压和当前温度, 返回pH值 (含温度补偿) ---- */
float     PhCal_Apply(float voltage, float temperature, const PhCalData *cal);

/* ---- 全局校准实例 (ph.c 使用) ---- */
extern PhCalData g_ph_cal;

#ifdef __cplusplus
}
#endif

#endif /* __CALIBRATION_H */
