#include <stdio.h>
#include <math.h>
#include <stdint.h>

#define R2          510.0f
#define ADC_MAX     16777215.0f
#define R0          100.0f
#define A           3.9083e-3f
#define B           -5.775e-7f

float adc_to_temp(uint32_t adc_code)
{
    // ===================== 【最关键一步】 =====================
    // 把 TM7707 24位无符号码 → 转成真实有符号值
    int32_t adc_signed = (int32_t)adc_code;
    if (adc_signed > 0x7FFFFF) 
        adc_signed -= 0x1000000;
    // =========================================================

    // 你的电路 最终正确公式
    float r_pt = R2 * (ADC_MAX / (- (float)adc_signed) - 1.0f);

    // PT100 转温度
    float temp = (-A + sqrtf(A*A - 4*B*(1 - r_pt/R0))) / (2*B);

    return temp;
}
