#ifndef __CALIBRATION_H
#define __CALIBRATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f0xx_hal.h"

/*
   校准数据结构
   公式: pH = (ADC_raw - zero_adc) / slope
   zero_adc: pH=0 时的理论 ADC 值
   slope:    每变化1个pH, ADC变化多少
*/
typedef struct {
    float   slope;
    float   zero_adc;
    uint8_t magic_ok;       // 0xA5 = 有效, 其他 = 未校准
} CalData;

/* 校准点: 缓冲液pH值 + 此时测得的ADC */
typedef struct {
    float   ref_ph;
    int32_t adc_raw;
} CalPoint;

/* 从Flash读取校准数据 */
CalData Cal_Load(void);

/* 保存校准数据到Flash */
void    Cal_Save(const CalData *cal);

/* 两点校准, 返回校准数据 */
CalData Cal_TwoPoint(const CalPoint *p1, const CalPoint *p2);

/* 应用校准: 输入原始ADC, 返回校准后的pH值 */
float   Cal_Apply(int32_t adc_raw, const CalData *cal);

#ifdef __cplusplus
}
#endif

#endif /* __CALIBRATION_H */
