# -*- coding: utf-8 -*-
"""TM7707 ADC 数据 -> PT100 电阻计算"""

codes_hex = [
    "0DEB5E","0DEB57","0DEB56","0DEB5D","0DEB6A","0DEB52","0DEB5E",
    "0DEB58","0DEB5D","0DEB6F","0DEB70","0DEB7F","0DEB81","0DEB8E",
    "0DEBA4","0DEB7E","0DEB9C","0DEBA8","0DEBD0","0DEBBB","0DEBD7",
    "0DEBCC","0DEBD8","0DEBBF","0DEBD3","0DEBA9","0DEBB3","0DEBC5",
    "0DEBCA","0DEBB9","0DEBB1","0DEBB2","0DEBA2","0DEBB9","0DEBCE",
    "0DEB96","0DEBA7","0DEB8F","0DEB9D","0DEB84","0DEBB2","0DEB97",
    "0DEB7A","0DEB96","0DEB9A","0DEB80","0DEB8A","0DEB78","0DEB92",
    "0DEB73","0DEB72","0DEB73","0DEB6B","0DEB63","0DEB5C","0DEB6D",
]

Vref = 2.5          # TM7707 基准电压
R2   = 510.0        # 参考电阻 510Ω
mid  = 2 ** 23      # 0x800000 = 8388608 (双极性零点)

codes = [int(h, 16) for h in codes_hex]
avg   = sum(codes) // len(codes)
cmin  = min(codes)
cmax  = max(codes)

print("=" * 55)
print("  TM7707 ADC → PT100 电阻计算")
print("=" * 55)
print(f"  样本数 : {len(codes)}")
print(f"  ADC 码 : 0x{cmin:06X} ~ 0x{cmax:06X}")
print(f"  平均值 : 0x{avg:06X} = {avg} (DEC)")
print()

# ─── 双极性 Offset Binary 公式 (AD7707 标准) ───
# Code = 2^23 * (1 + Vin / Vref)  →  Vin = Vref * (Code / 2^23 - 1)
V_avg_bp = Vref * (avg / mid - 1.0)
V_min_bp = Vref * (cmin / mid - 1.0)
V_max_bp = Vref * (cmax / mid - 1.0)

print("【双极性 Offset Binary 模式】(标准 AD7707 公式)")
print(f"  Vin = Vref * (Code / 2^23 - 1)")
print(f"  Vin(avg) = 2.5 * ({avg}/8388608 - 1)")
print(f"           = {V_avg_bp:.6f} V  (负值 → AIN+ < AIN-)")
print(f"  |Vin|    = {abs(V_avg_bp):.4f} V")
print()

# 结论: 所有 Code < 0x800000，所以 Vin 为负值
# |Vin| = 2.228V (幅值)，到底是 V_R2 还是 V_PT100 ?

# ─── 情况1: |Vin| = V_R2 ───
print("-" * 55)
print("【情况1】|Vin| = V_R2 (测R2两端)")
Vr2 = abs(V_avg_bp)
I1  = Vr2 / R2
Vpt1 = 2.5 - Vr2
Rpt1 = Vpt1 / I1
print(f"  V_R2     = {Vr2:.4f} V")
print(f"  电流 I   = {I1*1000:.4f} mA")
print(f"  V_PT100  = {Vpt1:.4f} V")
print(f"  R_PT100  = {Rpt1:.2f} Ω")
print(f"  T 近似   = { (Rpt1-100)/0.385:.1f} ℃  (PT100 线性近似)")
print()

# ─── 情况2: |Vin| = V_PT100 (AIN+接PT100上端, AIN-接PT100下端) ───
print("-" * 55)
print("【情况2】|Vin| = V_PT100 (测PT100两端)")
Vpt2 = abs(V_avg_bp)
Vr22 = 2.5 - Vpt2
I2   = Vr22 / R2
Rpt2 = Vpt2 / I2
print(f"  V_PT100  = {Vpt2:.4f} V")
print(f"  V_R2     = {Vr22:.4f} V")
print(f"  电流 I   = {I2*1000:.4f} mA")
print(f"  R_PT100  = {Rpt2:.2f} Ω")
print(f"  T 近似   = { (Rpt2-100)/0.385:.1f} ℃  (PT100 线性近似)")
print()

# ─── 情况3: 假设就是简单正电压 (code 直接当正值用) ───
print("-" * 55)
print("【情况3】Code 直接视为无符号正电压")
Vu = avg * Vref / (2**24)
I3 = Vu / R2
Vpt3 = 2.5 - Vu
Rpt3 = Vpt3 / I3
print(f"  Vin = {avg} * 2.5 / 2^24 = {Vu:.6f} V")
print(f"  V_R2     = {Vu:.6f} V")
print(f"  电流 I   = {I3*1000:.4f} mA")
print(f"  V_PT100  = {Vpt3:.6f} V")
print(f"  R_PT100  = {Rpt3:.2f} Ω")
print(f"  T 近似   = { (Rpt3-100)/0.385:.1f} ℃  (PT100 线性近似)")
print()

print("=" * 55)
print("  结论: 请确认 AIN+/AIN- 的实际接线方式")
print("  以及读数时 CH2 的 Setup 寄存器是 Bipolar 还是 Unipolar")
print("=" * 55)
