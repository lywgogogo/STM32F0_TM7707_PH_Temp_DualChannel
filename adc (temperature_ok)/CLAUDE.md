# STM32F0 + TM7707 ADC 采集项目

## 项目概述

本项目使用 **STM32F030F4Px** 微控制器，通过 **SPI** 接口驱动 **TM7707**（兼容 AD7707）16位/24位 Σ-Δ ADC 芯片，实现高精度模数转换。ADC 采集数据通过 **USART1** 串口输出。

硬件电路转化分析：
本项目那个adc数值转成真实温度的逻辑是
1.adc数据就是ain+减去ain-，这个差值就是r2分到的电压做的一个24位数值的映射，r2的上端是恒压的，所以可以求出2.5v->r2->pt100->gnd这个回路的电流，从而求出pt100的电阻
2.得到pt100电阻之后，再根据pt100的阻值转温度的关系式转换
r2的阻值是510欧

tm7707，基准电压2.5v，双极性读取，增益是1，
---
计算示例
假设你给的读数 68cc6c，按 TM7707 数据手册：双极性模式 = Offset Binary（偏移二进制），你说了“没有增益”即 Gain = 1，基准 VREF = 2.5 V。
24 位：
N = 24，2^N = 16777216，Mid = 2^(N−1) = 8388608
十六进制 → 十进制：
0x68CC6C = 6860908（你之前给的一致）
Offset Binary 转差分电压（TM7707 双极性范围 ±VREF/Gain）：
VDIFF=(Code−2的n-1次方/2的n-1次方)×VREF
	​代入：
Code − Mid = 6860908 − 8388608 = −1527700
VDIFF=（−1527700/8388608）
	×2.5=−0.18214067×2.5=−0.45535168 V
精确结果：
差分输入电压：
Vin(+) − Vin(−) = −0.45535168 V ≈ −0.455352 V
满量程范围：±2.5 V（Gain=1，FS = VREF/Gain → ±2.5 V）
如果你实际配置的 双极性范围是 ±VREF（某些固件写法会用 ±VREF 而非 ±VREF/Gain），那公式里乘 VREF 换成 (FS_range/2)，结果同上；若有人误用 ±VREF/2 范围则会不同，但 TM7707 手册标准是 ±VREF / Gain​ →这里 Gain=1 → ±2.5 V。
所以最终：−0.45535168 V（相对 AIN(−) 的差分电压）。
然后根据上面的硬件电路转化分析，得到R2的电压就是这个−0.45535168 V，
然后0.45535168/510=0.0008928A，这个就是2.5v->r2->pt100->gnd这个回路的电流
pt100的电压：2.5-0.45535168=2.04464832V
就可以再求出pt100的电阻了


## 1. 硬件平台

| 项目 | 参数 |
|---|---|
| **主控芯片** | STM32F030F4Px（Cortex-M0） |
| **ADC 芯片** | TM7707（24位 Σ-Δ ADC） |
| **通信接口** | SPI1（主模式） |
| **晶振** | HSE 外部晶振，PLL ×4 |
| **系统时钟** | PLLCLK（HSE × 4） |
| **IDE / 编译器** | Keil MDK 5.39 / ARMCC V5.06 update 7 |
| **HAL 库** | STM32F0xx HAL Driver |

---

## 2. 引脚连接

### 2.1 SPI1 接口（与 TM7707 通信）

| STM32 引脚 | 功能 | TM7707 引脚 |
|---|---|---|
| PA4 | CS（片选，软件控制） | CS |
| PA5 | SCK（时钟） | SCLK |
| PA7 | MISO（主入从出） | DOUT |
| PA6 | MOSI（主出从入） | DIN |

### 2.2 控制/状态信号

| STM32 引脚 | 功能 | TM7707 引脚 |
|---|---|---|
| PA3 | RST（复位） | RESET |
| PB1 | DRDY（数据就绪） | DRDY |

### 2.3 其他外设

| STM32 引脚 | 功能 |
|---|---|
| PA9 | USART1 TX（调试串口输出） |

---

## 3. SPI 通信配置

| 参数 | 值 | 说明 |
|---|---|---|
| **模式** | Master（主模式） | |
| **CPOL** | 1（SPI_POLARITY_HIGH） | 空闲时 SCK 为高电平 |
| **CPHA** | 1（SPI_PHASE_2EDGE） | 第二个边沿采样 |
| **数据位宽** | 8 bit | |
| **数据方向** | 2 线全双工 | |
| **波特率分频** | 64 分频 | |
| **NSS** | 软件控制 | CS 由 GPIO 手动控制 |
| **数据顺序** | MSB 先发（高位先行） | |

> **注意：** TM7707 要求 SPI 模式 3（CPOL=1, CPHA=1），即空闲时 SCK 高电平，数据在第二个边沿（上升沿）采样。

---

## 4. TM7707 寄存器配置

### 4.1 内部寄存器地址（通信寄存器 RS[2:0]）

| 寄存器 | RS[2:0] | 宽度 | 说明 |
|---|---|---|---|
| COMM | 000 | 8 bit | 通信寄存器 |
| SETUP | 001 | 8 bit | 设置寄存器 |
| FILTER_H | 010 | 8 bit（低4位有效） | 滤波高寄存器 FL[11:8] |
| DATA | 011 | 24 bit | 数据寄存器 |
| TEST | 100 | 8 bit | 测试寄存器 |
| FILTER_L | 101 | 8 bit | 滤波低寄存器 FL[7:0] |
| ZERO_CAL | 110 | 24 bit | 零点校准寄存器 |
| FULL_CAL | 111 | 24 bit | 满度校准寄存器 |

### 4.2 当前配置值

```
  SETUP      : 0x02
  FILTER_H   : 0x01
  FILTER_L   : 0x80
  TEST       : 0x80
  ZERO_CAL   : 0x1F 40 00
  FULL_CAL   : 0x57 61 AB
```

### 4.3 SETUP 寄存器解析 (0x02)

| 位 | 字段 | 值 | 含义 |
|---|---|---|---|
| 7:6 | MD | 00 | **Normal Mode**（正常工作模式） |
| 5:3 | G[2:0] | 000 | **Gain = 1** |
| 2 | B/U | 0 | **Bipolar**（双极性输入） |
| 1 | BUF | 1 | **Buffer ON**（缓冲器使能） |
| 0 | FSYNC | 0 | FSYNC = 0 |

### 4.4 滤波寄存器 (FL = 0x0180 = 384)

```
FILTER_H = 0x01    (FL[11:8] = 0001)
FILTER_L = 0x80    (FL[7:0]  = 1000 0000)
组合 FL = 0x0180 = 384
```

**陷波频率计算：**
$$f_{notch} = \frac{f_{CLK}}{128 \times FL} = \frac{2.4576\text{ MHz}}{128 \times 384} = 50\text{ Hz}$$

- 主时钟 f_CLK = 2.4576 MHz（TM7707 内部）
- FL 有效范围：19 ~ 4000
- 50 Hz 陷波用于抑制工频干扰

### 4.5 TEST 寄存器 (0x80)

测试寄存器，值为 `0x80`。

### 4.6 校准寄存器

| 寄存器 | 值（24 bit HEX） | 说明 |
|---|---|---|
| ZERO_CAL | `1F 40 00` | 零点校准值（自校准写入） |
| FULL_CAL | `57 61 AB` | 满度校准值（自校准写入） |

---

## 5. 工作流程

### 5.1 初始化流程

```
上电
 │
 ├─ HAL_Init()          ← HAL 库初始化
 ├─ SystemClock_Config() ← 配置系统时钟（HSE + PLL ×4）
 ├─ MX_GPIO_Init()      ← GPIO 初始化（CS、RST、DRDY）
 ├─ MX_SPI1_Init()      ← SPI1 初始化（模式3）
 ├─ MX_USART1_Init()    ← 串口初始化
 │
 └─ TM7707_Init(50Hz)
      │
      ├─ 1. 硬件复位：RST 拉低 5ms → 拉高 10ms
      ├─ 2. 同步时钟：CS=H，发送 40 个 SCLK 复位串行接口
      ├─ 3. 写入滤波字：CH1 和 CH2 均配置 FL=384（50Hz）
      ├─ 4. CH1 自校准
      └─ 5. CH2 自校准
```

### 5.2 主循环流程

```
while(1)
  │
  ├─ DumpAllRegs() → 串口输出全部寄存器值（CH1 + CH2）
  │
  └─ 检测 PB1 (DRDY) 是否拉低
       │
       ├─ 是 → 延时 1ms 消抖，再次确认
       │      └─ 读取 CH2 的 24-bit ADC 数据
       │         └─ 串口输出：XX XX XX（3字节 HEX）
       │
       └─ 否 → 继续循环
```

### 5.3 数据读取时序

TM7707 读取 24-bit ADC 数据：
1. 等待 DRDY 变低
2. 拉低 CS
3. 发送通信寄存器命令：`(0x03 << 4) | 0x08 | CH`（读 DATA 寄存器）
4. 连续传输 4 字节（1 命令 + 3 数据）
5. 拉高 CS
6. 组装 24-bit 值：`rx[1] << 16 | rx[2] << 8 | rx[3]`
7. 符号扩展：若 bit23=1，则 bit[31:24] 全部置 1

---

## 6. 软件架构

```
../Core/Src/
├── main.c              ← 主程序
├── spi.c               ← SPI1 初始化与 Msp
├── gpio.c              ← GPIO 初始化
├── usart.c             ← USART1 初始化
├── stm32f0xx_it.c      ← 中断服务函数
├── stm32f0xx_hal_msp.c ← HAL Msp 层
├── tm7707.c            ← TM7707 驱动（寄存器读写、校准、AD转换）
├── temperature.c       ← 温度计算
└── system_stm32f0xx.c  ← 系统初始化

../Core/Inc/
├── tm7707.h            ← TM7707 寄存器定义 + 函数声明
└── temperature.h       ← 温度计算声明
```

### 6.1 TM7707 驱动 API

| 函数 | 说明 |
|---|---|
| `TM7707_Reset()` | 硬件复位（RST 引脚） |
| `TM7707_SyncClock()` | 同步串行时钟接口 |
| `TM7707_Init(filter_word)` | 完整初始化（复位→滤波→自校准） |
| `TM7707_WriteReg(reg, ch, val)` | 写 8-bit 寄存器 |
| `TM7707_ReadReg(reg, ch)` | 读 8-bit 寄存器 |
| `TM7707_ReadRegMulti(reg, ch, buf, len)` | 读多字节寄存器（24-bit） |
| `TM7707_ReadData(ch)` | 读 24-bit ADC 转换值 |
| `TM7707_SetChannel(ch, gain)` | 切换通道并设置增益 |
| `TM7707_SetFilterWord(fw)` | 设置滤波字（CH1+CH2） |
| `TM7707_SelfCalibration(ch, gain)` | 通道自校准 |
| `TM7707_WaitDRDY()` | 等待 DRDY 就绪信号 |
| `TM7707_DumpAllRegs()` | 串口输出所有寄存器值（调试） |

---

## 7. TM7707 通道配置

| 通道 | 增益 | 模式 | 极性 | 缓冲 | 用途 |
|---|---|---|---|---|---|
| CH1 | Gain=1 | Normal | Bipolar | ON | — |
| CH2 | Gain=1 | Normal | Unipolar | ON | ADC 数据采集 |

> CH2 在 `SetChannel` 中配置为 **Unipolar**（单极性），而自校准和初始化时为 **Bipolar**（双极性），使用时应确认极性设置一致。

---

## 8. 项目文件说明

| 文件 | 说明 |
|---|---|
| `adc_data.uvprojx` | Keil µVision 工程文件 |
| `adc_data.uvoptx` | 工程选项（编辑器布局等） |
| `adc_data.uvguix.*` | 用户 GUI 布局 |
| `startup_stm32f030x6.s` | 启动文件 |
| `../adc_data.ioc` | STM32CubeMX 配置文件 |

---

## 9. 开发环境

| 工具 | 版本 |
|---|---|
| Keil MDK | 5.39 |
| ARM Compiler (ARMCC) | V5.06 update 7 (build 960) |
| STM32F0xx DFP | 2.0.0 |
| CMSIS Core | 4.5.0 |

---

> 最后更新：2026-06-11
