#include "tm7707.h"
#include <stdio.h>

extern SPI_HandleTypeDef hspi1;


/* ---- 单字节SPI收发(不控制CS, 由上层函数管理CS) ---- */
static uint8_t TM7707_SPI_Byte(uint8_t data)
{
    uint8_t rx;
    HAL_SPI_TransmitReceive(&hspi1, &data, &rx, 1, 100);
    return rx;
}

  void TM7707_WriteReg(uint8_t reg, uint8_t ch, uint8_t val)
  {
      uint8_t tx[2];
      uint8_t rx[2];
      tx[0] = (reg << 4) | TM7707_WRITE | (ch & 0x01);
      tx[1] = val;
      TM7707_CS_LOW();
      HAL_SPI_TransmitReceive(&hspi1, tx, rx, 2, 100);
      TM7707_CS_HIGH();
  }

  uint8_t TM7707_ReadReg(uint8_t reg, uint8_t ch)
  {
      uint8_t tx[2];
      uint8_t rx[2];
      tx[0] = (reg << 4) | TM7707_READ | (ch & 0x01);
      tx[1] = 0x00;
      TM7707_CS_LOW();
      HAL_SPI_TransmitReceive(&hspi1, tx, rx, 2, 100);
      TM7707_CS_HIGH();
      return rx[1];
  }



/* ---- 硬件复位 ---- */
void TM7707_Reset(void)
{
    TM7707_RST_LOW();
    HAL_Delay(5);
    TM7707_RST_HIGH();
    HAL_Delay(10);
}

/* ---- 同步时钟：CS保持高电平, 发送32+个SCLK脉冲复位串行接口 ---- */
void TM7707_SyncClock(void)
{
    uint8_t i;
    uint8_t tx = 0xFF;
    uint8_t rx;
    TM7707_CS_HIGH();
    for (i = 0; i < 5; i++) {
        HAL_SPI_TransmitReceive(&hspi1, &tx, &rx, 1, 100);
    }
}

/* ---- 等待DRDY变为低电平(数据就绪), 带超时防止死等 ---- */
void TM7707_WaitDRDY(void)
{
    uint32_t timeout = 5000000;  /* 约500ms, 自校准需要~100ms */
    while (TM7707_DRDY_READ() != GPIO_PIN_RESET) {
        if (--timeout == 0) return;
    }
}

/* ---- 通道自校准 ---- */
void TM7707_SelfCalibration(uint8_t ch, uint8_t gain)
{
    /* 启动自校准 */
    TM7707_WriteReg(TM7707_REG_SETUP, ch,
                    TM7707_MD_CAL_SELF | gain | TM7707_BIPOLAR | TM7707_BUF_ON | TM7707_FSYNC_0);
    TM7707_WaitDRDY();

    /* 切回正常模式 */
    TM7707_WriteReg(TM7707_REG_SETUP, ch,
                    TM7707_MD_NORMAL | gain | TM7707_BIPOLAR | TM7707_BUF_ON | TM7707_FSYNC_0);
    TM7707_WaitDRDY();
}

/* ---- 设置滤波字 (12位) ----
   滤波高(RS=010): bit[7:4]=0000, bit[3:0]=FL[11:8]
   滤波低(RS=101): bit[7:0]=FL[7:0]
   f_notch = f_CLK / (128 × FL),  FL范围: 19~4000
   2.4576MHz, 50Hz: FL=384=0x0180 → 滤波高=0x01, 滤波低=0x80    */
void TM7707_SetFilterWord(uint16_t filter_word)
{
	  TM7707_WriteReg(TM7707_REG_FILTER_H, TM7707_CH1, TM7707_FW_FH(filter_word));
      TM7707_WriteReg(TM7707_REG_FILTER_L, TM7707_CH1, TM7707_FW_FL(filter_word));
    
	TM7707_WriteReg(TM7707_REG_FILTER_H, TM7707_CH2,
                    TM7707_FW_FH(filter_word));
    TM7707_WriteReg(TM7707_REG_FILTER_L, TM7707_CH2,
                    TM7707_FW_FL(filter_word));
}

/* ---- 初始化TM7707 ---- */
void TM7707_Init(uint16_t filter_word)
{
    TM7707_CS_HIGH();
    TM7707_RST_HIGH();

    /* 1. 硬件复位 */
    TM7707_Reset();

    /* 2. 同步通信时钟 */
    TM7707_SyncClock();

    /* 3. 配置滤波寄存器 (必须在自校准之前) */
    TM7707_SetFilterWord(filter_word);

    /* 4. CH1 自校准 */
    TM7707_SelfCalibration(TM7707_CH1, TM7707_GAIN_1);//ok

    /* 5. CH2 自校准 */
    TM7707_SelfCalibration(TM7707_CH2, TM7707_GAIN_1);//ok
}


/* ---- 读取ADC数据(24位), CS保持低贯穿整个事务 ---- */
int32_t TM7707_ReadData(uint8_t ch)
{
    uint8_t  tx[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t  rx[4];
    int32_t  value;

    /* 构造通信寄存器命令: 读DATA寄存器 */
    tx[0] = (TM7707_REG_DATA << 4) | TM7707_READ | (ch & 0x01);

    TM7707_CS_LOW();
    /* 一次性传输4字节: 命令 + 3数据, 避免多次调用间的时序间隙 */
    HAL_SPI_TransmitReceive(&hspi1, tx, rx, 4, 100);
    TM7707_CS_HIGH();  
		//spi通信高位先行
		//0000 0000 0000 0000 0000 0000 0000 0000
		//这个rx[1]原本是八位，然后强制类型转换为32位，也是高位补0
   

		/* 组装24位有符号值并做符号扩展
       rx[1]=高8位[23:16], rx[2]=中8位[15:8], rx[3]=低8位[7:0]
       bit23是符号位: 为1时需将bit[31:24]全部置1 */
    {
        uint32_t raw = ((uint32_t)rx[1] << 16)
                     | ((uint32_t)rx[2] << 8)
                     |  (uint32_t)rx[3];

        if (raw & 0x800000) {           /* bit23=1 → 负值 */
            raw |= 0xFF000000;          /* 符号扩展到bit[31:24] */
        }
        value = (int32_t)raw;
    }
    return value;
}

/* ---- 切换通道并设置增益 ---- */
void TM7707_SetChannel(uint8_t ch, uint8_t gain)
{
    TM7707_WriteReg(TM7707_REG_SETUP, ch,
                    TM7707_MD_NORMAL | gain | TM7707_UNIPOLAR | TM7707_BUF_ON | TM7707_FSYNC_0);
    HAL_Delay(200);
}



/* ---- 多字节读寄存器: 先写通信寄存器(含通道), 再读 len 字节 ---- */
void TM7707_ReadRegMulti(uint8_t reg, uint8_t ch, uint8_t *buf, uint8_t len)
{
    uint8_t i;
    TM7707_CS_LOW();
    /* 发送通信寄存器命令: RS[2:0]=reg, R/W=1(读), CH=ch */
    TM7707_SPI_Byte((reg << 4) | TM7707_READ | (ch & 0x01));
    /* 连续读取 len 字节, SCLK 在每个 dummy 0xFF 发送后返回寄存器数据 */
    for (i = 0; i < len; i++) {
        buf[i] = TM7707_SPI_Byte(0xFF);
    }
    TM7707_CS_HIGH();
}

/* ---- Dump 全部内部寄存器到串口 (调试用) ----
   逐个通道读取 Setup / Filter_H / Filter_L / Test / Zero_Cal(24b) / Full_Cal(24b)
   输出为十六进制 HEX 格式                                        */
void TM7707_DumpAllRegs(void)
{
    extern UART_HandleTypeDef huart1;
    char    msg[120];
    uint8_t ch, len;
    uint8_t buf[4];

    for (ch = 0; ch <= 1; ch++) {
        len = sprintf(msg, "\r\n===== CH%d Registers =====\r\n", ch + 1);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);

        /* Setup 寄存器 (8-bit) */
        buf[0] = TM7707_ReadReg(TM7707_REG_SETUP, ch);
        len = sprintf(msg, "  SETUP      : 0x%02X\r\n", buf[0]);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);

        /* Filter High 寄存器 (8-bit, 低4位有效) */
        buf[0] = TM7707_ReadReg(TM7707_REG_FILTER_H, ch);
        len = sprintf(msg, "  FILTER_H   : 0x%02X\r\n", buf[0]);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);

        /* Filter Low 寄存器 (8-bit) */
        buf[0] = TM7707_ReadReg(TM7707_REG_FILTER_L, ch);
        len = sprintf(msg, "  FILTER_L   : 0x%02X\r\n", buf[0]);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);

        /* Test 寄存器 (8-bit) */
        buf[0] = TM7707_ReadReg(TM7707_REG_TEST, ch);
        len = sprintf(msg, "  TEST       : 0x%02X\r\n", buf[0]);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);

        /* Zero Calibration 寄存器 (24-bit) */
        TM7707_ReadRegMulti(TM7707_REG_ZERO_CAL, ch, buf, 3);
        len = sprintf(msg, "  ZERO_CAL   : 0x%02X %02X %02X\r\n",
                      buf[0], buf[1], buf[2]);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);

        /* Full Calibration 寄存器 (24-bit) */
        TM7707_ReadRegMulti(TM7707_REG_FULL_CAL, ch, buf, 3);
        len = sprintf(msg, "  FULL_CAL   : 0x%02X %02X %02X\r\n",
                      buf[0], buf[1], buf[2]);
        HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
    }

    len = sprintf(msg, "=========================\r\n");
    HAL_UART_Transmit(&huart1, (uint8_t *)msg, len, 100);
}
