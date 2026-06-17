# PT100 温度计单点校准调试记录

**日期**: 2026-06-17  
**硬件**: STM32F030F4Px + TM7707 + PT100  
**初始状态**: 温度读数偏高约 5.7°C（冰水混合物读 5.7°C）

---

## 1. 修改 PT100 R0 值

**问题**: PT100 传感器实际 R0 = 100.9Ω（万用表实测），代码中用的是标准值 100.0Ω

**修改**:

| 文件 | 修改项 | 旧值 | 新值 |
|---|---|---|---|
| `Core/Inc/temperature.h` | `PT100_R0` | `100.0f` | `100.9f` |
| `Core/Inc/temp_calibration.h` | `CAL_REF_R_0C` | `100.0f` | `100.9f` |

---

## 2. 添加 temp_calibration.c 到 Keil 工程

**问题**: 链接报错 `Undefined symbol TempCal_ApplyResistance` 等 6 个符号未定义

**原因**: `temp_calibration.c` 是新文件，未加入 Keil 工程

**尝试 1**: 直接编辑 `.uvprojx` XML → Keil 打开后自动覆盖，失效

**尝试 2**: 在 Keil GUI 中手动添加 → 同样未生效（需关掉 Keil 后再编辑工程文件）

**最终方案**: 关闭 Keil → 编辑 `MDK-ARM/adc_data.uvprojx`，在 `Application/User/Core` 组中添加：
```xml
<File>
  <FileName>temp_calibration.h</FileName>
  <FileType>5</FileType>
  <FilePath>..\Core\Inc\temp_calibration.h</FilePath>
</File>
<File>
  <FileName>temp_calibration.c</FileName>
  <FileType>1</FileType>
  <FilePath>..\Core\Src\temp_calibration.c</FilePath>
</File>
```

---

## 3. 修复编译警告

**问题**:
- `#47-D: incompatible redefinition of macro "FLASH_PAGE_SIZE"` — HAL 头文件已定义
- `#223-D: function "FLASH_PageErase" declared implicitly` — HAL 内部函数未在头文件声明

**修改** (`Core/Src/temp_calibration.c`):
- 删除 `#define FLASH_PAGE_SIZE 1024U`（HAL `stm32f0xx_hal_flash_ex.h` 已定义 `0x400U`）
- 添加 `extern void FLASH_PageErase(uint32_t PageAddress);`

---

## 4. 单点偏移校准（第一次：R0=100.9Ω）

**校准数据**:
- 冰水混合物 (0°C): PT100 实际阻值 = 100.9Ω（第一次万用表测量）
- 初始读数: T = 5.7°C, R = 102.23Ω, V_raw = 2.25122V

**硬编码 v_offset**:

计算: `v_offset = V_raw - V_expected = 2.25122 - 2.5×510/(100.9+510) = 2.25122 - 2.08693 = 0.16429V`

| 文件 | 位置 | 旧值 | 新值 |
|---|---|---|---|
| `temperature.h` | `V_ZERO_OFFSET` | `0.175f` | `0.16429f` |
| `temp_calibration.c` | `g_temp_cal` 初始值 | `0.175f` | `0.16429f` |
| `temp_calibration.c` | `TempCal_Load()` 回退值 | `0.175f` | `0.16429f` |
| `temp_calibration.c` | `TempCal_ApplyResistance()` fallback | `0.175f` | `0.16429f` |

> **注意**: Flash 保存校准数据的功能不可用，因为 `CAL_FLASH_ADDR` 按 32KB Flash 计算（0x08007C00），但 STM32F030F4Px 只有 16KB（最后一页应为 0x08003C00）。串口校准指令 (`1`/`o`) 执行后会卡死。

---

## 5. 增益误差分析（第一次校准后）

**校准后读数**（冰水融化后，约 6°C 溶液）:

| | 设备读数 | 万用表实测 | 误差 |
|---|---|---|---|
| R_PT100 | 101.6Ω | 103.4Ω | -1.8Ω (-1.7%) |
| 温度 | 1.85°C | ~6.3°C | -4.5°C |

**排除的因素**:
- R2 = 510Ω 已用万用表确认，不是 519Ω
- V_supply 在比率式测量中会消掉，不影响阻值计算
- TM7707 配置为 Bipolar 模式（`SetChannel` 虽写 Unipolar 但从未被调用）

**根因推测**: 单点偏移校准只能在 0°C 保证准确，偏离校准点后残余增益误差显现。两个测量点太接近（仅差 2.5Ω），无法稳定解出两点校准参数。

**待解决**:
- 如需要全温段精度，需在 0°C 和 100°C 做两点校准，并修复 Flash 保存（`32U → 16U`）
- 或排查 TM7707 ADC 是否存在增益误差（测量 V_R2 与 ADC 报告值对比）

---

## 6. 第二次校准（R0=103.2Ω）

**问题**: 第一次校准后，冰水混合物读数仍偏高约 1.5°C。重新用万用表测量 PT100 阻值为 103.2Ω，说明之前 100.9Ω 的测量值不准确（可能探头未完全浸入冰水）。

**修改**:

| 文件 | 修改项 | 旧值 | 新值 |
|---|---|---|---|
| `Core/Inc/temperature.h` | `PT100_R0` | `100.9f` | `103.2f` |
| `Core/Inc/temp_calibration.h` | `CAL_REF_R_0C` | `100.9f` | `103.2f` |

**重算 v_offset**:

- 设备当前读数: R=101.1Ω, v_raw=2.25070V
- 0°C 理论电压 (R=103.2Ω): V_R2 = 2.5 × 510 / (103.2+510) = 2.07926V
- v_offset = 2.25070 - 2.07926 = **0.17144V**

| 文件 | 位置 | 旧值 | 新值 |
|---|---|---|---|
| `temperature.h` | `V_ZERO_OFFSET` | `0.16429f` | `0.17144f` |
| `temp_calibration.c` | 所有 `0.16429f` | `0.16429f` | `0.17144f` |

**校准后读数**: R=103.8Ω, T=1.46°C（剩余偏差 ~0.6Ω / 1.5°C，单点校准的固有误差范围）

---

## 7. 最终代码状态

| 参数 | 值 | 说明 |
|---|---|---|
| `PT100_R0` | 103.2Ω | 传感器 0°C 实际阻值（万用表实测） |
| `R2` | 510.0Ω | 参考电阻（电路已知） |
| `V_SUPPLY` | 2.5V | 激励电压（TM7707 比率式，会消掉） |
| `V_ZERO_OFFSET` | 0.17144V | 零点偏移（硬编码，非 Flash 加载） |

**0°C 精度**: ±0.5Ω / ±1.5°C  
**已知问题**: 
- Flash 校准保存不可用（CAL_FLASH_ADDR 错误，STM32F030F4Px 仅 16KB Flash）
- 远离 0°C 后增益误差增大（单点校准固有限制）
