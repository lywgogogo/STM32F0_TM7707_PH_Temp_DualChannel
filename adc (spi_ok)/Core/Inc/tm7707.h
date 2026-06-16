#ifndef __TM7707_H
#define __TM7707_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f0xx_hal.h"
#include "spi.h"

/* ---- 引脚定义 ---- */
#define TM7707_CS_PIN          GPIO_PIN_4
#define TM7707_CS_PORT         GPIOA
#define TM7707_RST_PIN         GPIO_PIN_3
#define TM7707_RST_PORT        GPIOA
#define TM7707_DRDY_PIN        GPIO_PIN_1
#define TM7707_DRDY_PORT       GPIOB

#define TM7707_CS_LOW()        HAL_GPIO_WritePin(TM7707_CS_PORT, TM7707_CS_PIN, GPIO_PIN_RESET)
#define TM7707_CS_HIGH()       HAL_GPIO_WritePin(TM7707_CS_PORT, TM7707_CS_PIN, GPIO_PIN_SET)
#define TM7707_RST_LOW()       HAL_GPIO_WritePin(TM7707_RST_PORT, TM7707_RST_PIN, GPIO_PIN_RESET)
#define TM7707_RST_HIGH()      HAL_GPIO_WritePin(TM7707_RST_PORT, TM7707_RST_PIN, GPIO_PIN_SET)
#define TM7707_DRDY_READ()     HAL_GPIO_ReadPin(TM7707_DRDY_PORT, TM7707_DRDY_PIN)

/* ---- 通信寄存器：bit7=0, bit6-4=RS[2:0], bit3=R/W, bit2=STBY, bit1-0=CH[1:0] ---- */
#define TM7707_REG_COMM        0x00
#define TM7707_REG_SETUP       0x01
#define TM7707_REG_FILTER_H    0x02   /* 滤波高寄存器: bit[7:4]=0000, bit[3:0]=FL[11:8] */
#define TM7707_REG_DATA        0x03
#define TM7707_REG_TEST        0x04
#define TM7707_REG_FILTER_L    0x05   /* 滤波低寄存器: bit[7:0]=FL[7:0] */
#define TM7707_REG_ZERO_CAL    0x06
#define TM7707_REG_FULL_CAL    0x07

/* ---- 12位滤波字: f_notch = f_CLK / (128 × FL) ----
   2.4576MHz, 50Hz: FL=384=0x0180 → 滤波高=0x01(FL[11:8]), 滤波低=0x80(FL[7:0])
   FL有效范围: 19~4000 (超出将导致工作不确定)                          */
#define TM7707_FILTER_50HZ      0x0180   /* 2.4576MHz → 50Hz   */
//  0x0180   0000 0001 1000 0000
#define TM7707_FILTER_60HZ      0x0140   /* 2.4576MHz → 60Hz   */
#define TM7707_FW_FH(fw)        (((fw) >> 8) & 0x0F)   /* FL[11:8] → 滤波高寄存器低4位 */
#define TM7707_FW_FL(fw)        ((fw) & 0xFF)           /* FL[7:0]  → 滤波低寄存器 */

#define TM7707_WRITE           0x00
#define TM7707_READ            0x08

#define TM7707_CH1             0x00
#define TM7707_CH2             0x01

/* ---- 设置寄存器 bit7-6=MD, bit5-3=G[2:0], bit2=B/U, bit1=BUF, bit0=FSYNC ---- */
#define TM7707_MD_NORMAL       0x00
#define TM7707_MD_CAL_SELF     0x40 
#define TM7707_MD_CAL_ZERO     0x80
#define TM7707_MD_CAL_FULL     0xC0

#define TM7707_GAIN_1          0x00
#define TM7707_GAIN_2          0x08
#define TM7707_GAIN_4          0x10
#define TM7707_GAIN_8          0x18
#define TM7707_GAIN_16         0x20
#define TM7707_GAIN_32         0x28
#define TM7707_GAIN_64         0x30
#define TM7707_GAIN_128        0x38

#define TM7707_BIPOLAR         0x00
#define TM7707_UNIPOLAR        0x04

#define TM7707_BUF_OFF         0x00
#define TM7707_BUF_ON          0x02

#define TM7707_FSYNC_0         0x00
#define TM7707_FSYNC_1         0x01

/* ---- 函数声明 ---- */
void     TM7707_Reset(void);
void     TM7707_SyncClock(void);
void     TM7707_WriteReg(uint8_t reg, uint8_t ch, uint8_t val);
uint8_t  TM7707_ReadReg(uint8_t reg, uint8_t ch);
void     TM7707_ReadRegMulti(uint8_t reg, uint8_t ch, uint8_t *buf, uint8_t len);
void     TM7707_WaitDRDY(void);
void     TM7707_SelfCalibration(uint8_t ch, uint8_t gain);
void     TM7707_Init(uint16_t filter_word);
void     TM7707_SetFilterWord(uint16_t filter_word);
int32_t  TM7707_ReadData(uint8_t ch);
void     TM7707_SetChannel(uint8_t ch, uint8_t gain);
void     TM7707_DumpAllRegs(void);

#ifdef __cplusplus
}
#endif

#endif /* __TM7707_H */
