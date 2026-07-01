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
  ├─ 1. 等待 CH2 DRDY 拉低 (温度通道)
  │     ├─ 读取 CH2 24-bit ADC → 差分电压
  │     ├─ 应用温度校准 → PT100 阻值
  │     └─ CVD 方程 → 温度 (℃)
  │
  ├─ 2. Ph_ReadAndConvert() → 读取 CH1 pH
  │     ├─ 切换 TM7707 到 CH1 (Bipolar)
  │     ├─ 等待 DRDY → 读取 CH1 ADC → 差分电压
  │     ├─ 应用 pH 校准 (含 Nernst 温度补偿) → pH 值
  │     └─ 切换回 CH2
  │
  ├─ 3. 串口输出: T=xx.xx C  R=xx.x ohm  pH=x.xx
  │
  └─ 4. 检测串口校准指令 (非阻塞, 1ms超时)
        ├─ 温度校准: '1' '2' 's' 'o'
        └─ pH 校准:  'a' 'b' 'c' 'p' 'q'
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
├── main.c              ← 主程序 (双通道: CH1=pH, CH2=温度)
├── spi.c               ← SPI1 初始化与 Msp
├── gpio.c              ← GPIO 初始化
├── usart.c             ← USART1 初始化
├── stm32f0xx_it.c      ← 中断服务函数
├── stm32f0xx_hal_msp.c ← HAL Msp 层
├── tm7707.c            ← TM7707 驱动（寄存器读写、校准、AD转换）
├── temperature.c       ← 温度计算 (CH2)
├── temp_calibration.c  ← 温度校准（单点/两点、Flash存储）
├── ph.c                ← pH 计算 (CH1, 封装通道切换+ADC读取+校准)
├── calibration.c       ← pH 校准（两点/单点、Flash存储、Nernst温度补偿）
└── system_stm32f0xx.c  ← 系统初始化

../Core/Inc/
├── tm7707.h            ← TM7707 寄存器定义 + 函数声明
├── temperature.h       ← 温度计算声明
├── temp_calibration.h  ← 温度校准数据结构与API
├── ph.h                ← pH 测量模块声明
└── calibration.h       ← pH 校准数据结构与API (PhCalData, PhCalPoint)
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
| CH1 | Gain=1 | Normal | Bipolar | ON | **pH 测量** (pH 探头通过运放缓冲输入) |
| CH2 | Gain=1 | Normal | Bipolar | ON | **温度测量** (PT100 分压电路) |

> 两个通道均在 `TM7707_Init` 中自校准为 Bipolar 模式。CH1 在 `Ph_ReadAndConvert()` 中显式写为 Bipolar, CH2 在 main 中同样保持 Bipolar 模式。不再使用 `TM7707_SetChannel`（Unipolar 版本）。

---

## 8. 系统校准

### 8.1 为什么需要校准

当前代码使用电路标称参数计算温度：

```c
#define V_SUPPLY  2.5f      // 标称激励电压
#define R2        510.0f    // 标称参考电阻
```

**实际电路中，这两个参数存在公差：**

| 参数 | 标称值 | 典型公差 | 实际可能范围 |
|---|---|---|---|
| 2.5V 基准源 | 2.500V | ±1% | 2.475V ~ 2.525V |
| R2=510Ω | 510.00Ω | ±0.1%~±1% | 505Ω ~ 515Ω |

**误差影响分析：**

电路拓扑：`V_supply → R2(510Ω) → PT100 → GND`

分压公式：`R_PT100 = R2 × (V / V_R2 - 1)`

若实际 V=2.475V、R2=513Ω（均处于公差范围内），用错误参数计算的温度偏差：

| 真实温度 | 真实 R_PT100 | 测出 R_PT100（V=2.5, R2=510） | 温度误差 |
|---|---|---|---|
| 0℃ | 100.0Ω | 102.1Ω | **+5.3℃** |
| 27℃ | 110.5Ω | 112.7Ω | +5.5℃ |
| 100℃ | 138.5Ω | 141.2Ω | **+6.8℃** |

**这是增益误差（斜率偏了），不是固定偏移。** 单点 V_ZERO_OFFSET 补偿只在校准点附近准确，远离该点误差会增大。

### 8.2 当前校准状态

| 层级 | 校准方式 | 消除的误差 | 状态 |
|---|---|---|---|
| TM7707 内部 | `SelfCalibration()` — 自动写入 ZERO_CAL / FULL_CAL | ADC 芯片内部失调和增益 | ✅ 已做 |
| 软件偏移 | `V_ZERO_OFFSET = 0.17144V` — 0℃ 单点修正（硬编码） | 信号链固定偏移 | ✅ 已做 |
| 软件增益 | **缺失** — 需要两点校准确定真实的 V、R2 | 基准电压容差 + R2 电阻容差 | ❌ 未做 |

**当前校准参数（硬编码）**:
```c
#define V_SUPPLY         2.5f        // 激励电压（TM7707 比率式测量，会消掉）
#define R2               510.0f      // 参考电阻（电路已知）
#define V_ZERO_OFFSET    0.17144f    // 零点偏移（0℃ 冰水混合物校准）
#define PT100_R0         103.2f      // PT100 传感器 0℃ 实测阻值
```

> **注意**: 当前使用硬编码校准值。Flash 校准存储功能暂不可用，因为 `CAL_FLASH_ADDR` 按 32KB Flash 计算（0x08007C00），但 STM32F030F4Px 仅有 16KB Flash（最后一页应为 0x08003C00，需将 `32U` 改为 `16U`）。详见 `debug_record_2026-06-17.md`。

### 8.3 两点校准原理

**核心思想：** 用两个已知温度的标准液，反算出电路的真实 V_supply 和 R2，替代标称值。

校准的是**电路常数**，不是温度拟合。PT100 的非线性关系（Callendar-Van Dusen 方程）保持不变。

```
信号链: ADC码 → V_R2 → (用V/R2换算) → R_PT100 → (CVD方程) → 温度
                      ↑ 两点校准修正这步     ↑ 保持原有的非线性精度
```

### 8.4 校准流程

**准备：**
1. 冰水混合物（0℃）→ PT100 标准阻值 100.00Ω
2. 沸水（100℃, 标准大气压）→ PT100 标准阻值 138.51Ω

**步骤：**
1. PT100 放入 0℃ 冰水混合物，稳定后读取 ADC 码
2. 将 ADC 码转为原始电压 v₁（**不含 V_ZERO_OFFSET 修正**，即 `ADC_CodeToVoltage(code)` 的原始输出）
3. PT100 放入 100℃ 沸水，稳定后读取 ADC 码
4. 转为原始电压 v₂
5. 代入公式计算真实电路参数

### 8.5 数学推导

**已知量：**

| | 温度 | PT100 标准阻值 | 测得 R2 两端电压 |
|---|---|---|---|
| 点1 | 0℃ | R₁ = 100.00Ω | v₁ |
| 点2 | 100℃ | R₂ = 138.51Ω | v₂ |

**分压公式：**  `R_PT100 = R2 × (V / V_R2 - 1)`

**推导：**

由分压公式对两点分别列出：

```
R₁ = R2 × (V / v₁ - 1)    →    R2 = R₁v₁ / (V - v₁)   ...①
138.51 = R2 × (V / v₂ - 1) →    R2 = 138.51v₂ / (V - v₂)   ...②
```

令 ① = ②，消去 R2：

```
R₁v₁(V - v₂) = 138.51 × v₂(V - v₁)
V · (R₁v₁ - 138.51v₂) = v₁v₂(R₁ - 138.51)

V = v₁ · v₂ · (R₁ - 138.51) / (R₁v₁ - 138.51v₂)
```

其中 R₁ = 100.00。

**校准结果公式：**

```
                    v₁ × v₂ × (100.00 - 138.51)
V_supply_eff  =  ─────────────────────────────────
                    100.00v₁ - 138.51v₂

                    100.00 × v₁
R2_eff        =  ─────────────────
                   V_supply_eff - v₁
```

**验证：** 校准得到的 V_supply_eff 应接近 2.5V，R2_eff 应接近 510Ω。若偏差超过 ±5%，检查电路或测量过程。

### 8.6 校准后使用

将 `temperature.h` 中的宏替换为校准值：

```c
// #define V_SUPPLY         2.5f        ← 删掉
// #define R2               510.0f      ← 删掉
// #define V_ZERO_OFFSET    0.175f      ← 不再需要

/* 由两点校准写入 Flash，开机自动加载 */
extern float cal_v_supply;    // 从 Flash 加载的真实激励电压
extern float cal_r2;          // 从 Flash 加载的真实参考电阻
```

`TM7707_ReadPT100Resistance()` 改用 `cal_v_supply` / `cal_r2`，并去掉 `v_r2 -= V_ZERO_OFFSET` 那一步。

### 8.7 校准数据存储

利用 Flash 最后一页存储校准数据，上电自动加载。

**存储地址**: `CAL_FLASH_ADDR`（`temp_calibration.c` 中定义，当前 `0x08007C00`）

> **已知问题**: 代码中 `32U * FLASH_PAGE_SIZE` 按 32KB Flash 计算，但 STM32F030F4Px 只有 16KB。正确地址应为 `0x08003C00`（`16U * FLASH_PAGE_SIZE - FLASH_PAGE_SIZE`）。当前 Flash 保存功能不可用，使用硬编码校准值。修复时改为 `16U` 即可。

存储布局（`TEMP_CAL_OFFSET=16`，共 16 字节）：

| 偏移 | 内容 | 说明 |
|---|---|---|
| 0 | magic_ok (0xA5) | 校准有效标志 |
| 1 | two_point_done (0xA5) | 两点校准完成标志 |
| 2-3 | 保留 | — |
| 4-7 | v_supply_eff (float) | 真实激励电压 |
| 8-11 | r2_eff (float) | 真实参考电阻 |
| 12-15 | v_offset (float) | 零点偏移电压 |

---

## 9. pH 校准

### 9.1 pH 测量原理

pH 探头输出电压与 pH 值呈线性关系（Nernst 方程）：

```
E = E0 - slope × pH

即:  pH = (zero_voltage - V_measured) / slope
```

| 参数 | 25℃ 理论值 | 说明 |
|---|---|---|
| `slope` | **-0.05916 V/pH** | Nernst 斜率，负值表示 pH 升高电压降低 |
| `zero_voltage` | — | pH=0 时的电压 (V)，由校准推算 |

**温度影响:** Nernst 斜率与绝对温度成正比。

```
slope(T) = slope(T_cal) × (T + 273.15) / (T_cal + 273.15)
```

> 例: 25℃ 时 slope=0.05916, 15℃ 时 slope≈0.0572 V/pH。不补偿会引入约 3.5% 误差。

### 9.2 电路连接

```
pH探头 BNC → 运放电压跟随器 (阻抗匹配) → TM7707 CH1 (AIN1+, Bipolar)
```

- pH 探头是高阻抗信号源，TM7707 CH1 必须保持 **Buffer ON**
- 运放缓冲后输入 AIN1+，AIN1- 接参考电平

### 9.3 校准数据结构

```c
typedef struct {
    float   slope;           // V/pH, 25℃理想值约 -0.05916
    float   zero_voltage;    // pH=0时的电压 (V)
    float   cal_temp;        // 校准时的温度 (℃), 用于温度补偿
    uint8_t two_point_done;  // 0xA5 = 已完成两点校准
    uint8_t magic_ok;        // 0xA5 = 校准数据有效
} PhCalData;
```

### 9.4 两点校准原理

用两种已知 pH 的标准缓冲液（如 pH 4.00 和 pH 6.86），记录各自电压：

**已知:** 点1 (pH1, V1), 点2 (pH2, V2)

**线性关系:** `V = zero_voltage - slope × pH`

```
slope        = -(V2 - V1) / (pH2 - pH1)
zero_voltage = V1 + slope × pH1
```

> 注意: pH 升高 → 电压降低，因此 slope 为负值。缓冲液 pH 差值不能为 0。

**验证:** 计算出的 slope 应接近 -0.059 V/pH (25℃)，偏差超过 ±10% 说明探头老化需更换。

### 9.5 校准流程

**准备:**
1. pH 4.00 标准缓冲液
2. pH 6.86 (或 pH 9.18) 标准缓冲液
3. 两种缓冲液温度尽量接近 25℃

**步骤:**
1. pH 探头放入 pH 4.00 缓冲液 → 稳定后串口发送 `a`
2. 清洗探头 → 放入 pH 6.86 缓冲液 → 稳定后串口发送 `b`（碱性可用 `c` 记录 pH 9.18）
3. 串口发送 `p` → 计算并保存两点校准

### 9.6 串口校准指令

| 指令 | 功能 |
|---|---|
| `a` | 记录 pH 校准点1 (pH 4.00 缓冲液) |
| `b` | 记录 pH 校准点2 (pH 6.86 缓冲液) |
| `c` | 记录 pH 校准点2 (pH 9.18 缓冲液, 碱性替代) |
| `p` | 执行两点校准并保存到 Flash |
| `q` | 快速单点偏移校准 (只用点1, slope使用理论值) |
| `1` `2` `s` `o` | 温度校准指令 (不变) |

### 9.7 pH 测量 API (ph.h)

```c
void  Ph_Init(void);       // 上电从 Flash 加载 pH 校准数据
float Ph_ReadAndConvert(    // 完整 CH1 读取: 切换通道→读ADC→校准→切回CH2
    float temperature,      //   当前温度 (℃), 用于 Nernst 温度补偿
    float *voltage_out);    //   输出原始电压 (V), 可为 NULL
void  Ph_ProcessUartChar(   // 处理串口 pH 校准指令
    uint8_t ch, float v_raw, float ph_current, float temperature);
```

### 9.8 默认参数 (未校准时)

```c
slope        = -0.05916 V/pH    // Nernst 理论值 @25℃
zero_voltage = 0.41412 V       // 假设 pH=7 时电压为 0V (理想情况)
cal_temp     = 25.0℃
```

> 未校准读数仅供参考。建议尽快用标准缓冲液进行两点校准。

---

## 10. Flash 存储布局 (完整)

STM32F030x6: 32KB Flash, 每页 1KB, 最后一页起始 `0x08007C00`

| 偏移 | 大小 | 模块 | 内容 |
|---|---|---|---|
| 0 | 1B | pH 校准 | magic_ok (0xA5) |
| 1 | 1B | pH 校准 | two_point_done (0xA5) |
| 2-3 | 2B | pH 校准 | cal_temp (int16, 0.1℃) |
| 4-7 | 4B | pH 校准 | slope (float, V/pH) |
| 8-11 | 4B | pH 校准 | zero_voltage (float, V) |
| 12-15 | 4B | — | 保留 |
| 16 | 1B | 温度校准 | magic_ok (0xA5) |
| 17 | 1B | 温度校准 | two_point_done (0xA5) |
| 18-19 | 2B | 温度校准 | 保留 |
| 20-23 | 4B | 温度校准 | v_supply_eff (float) |
| 24-27 | 4B | 温度校准 | r2_eff (float) |
| 28-31 | 4B | 温度校准 | v_offset (float) |

> **互相备份机制:** `PhCal_Save()` 在擦除前备份温度数据(偏移16~31)并写回; `TempCal_Save()` 在擦除前备份 pH 数据(偏移0~11)并写回。保存一种校准不会丢失另一种。

> **已知问题:** 代码中 `32U * FLASH_PAGE_SIZE` 按 32KB Flash 计算，但 STM32F030F4Px 只有 16KB。正确地址应为 `0x08003C00`。修复时改为 `16U` 即可。

---

## 11. 项目文件说明

| 文件 | 说明 |
|---|---|
| `adc_data.uvprojx` | Keil µVision 工程文件 |
| `adc_data.uvoptx` | 工程选项（编辑器布局等） |
| `adc_data.uvguix.*` | 用户 GUI 布局 |
| `startup_stm32f030x6.s` | 启动文件 |
| `../adc_data.ioc` | STM32CubeMX 配置文件 |
| `../SCH_Schematic1_2026-06-28.pdf` | 电路原理图 |

---

## 12. 开发环境

| 工具 | 版本 |
|---|---|
| Keil MDK | 5.39 |
| ARM Compiler (ARMCC) | V5.06 update 7 (build 960) |
| STM32F0xx DFP | 2.0.0 |
| CMSIS Core | 4.5.0 |

---

> 最后更新：2026-07-01
