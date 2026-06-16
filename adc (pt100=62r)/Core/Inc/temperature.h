#ifndef __TEMPERATURE_H
#define __TEMPERATURE_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f0xx_hal.h"

float adc_to_temp(uint32_t adc_code);
#ifdef __cplusplus
}
#endif

#endif /* __TEMPERATURE_H */
