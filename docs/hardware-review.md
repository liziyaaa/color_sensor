# 硬件连接与审查记录

## 实际引脚

| 功能 | nRF52832 引脚 |
|---|---|
| TCS34725-1 SCL / SDA / INT | P0.04 / P0.05 / P0.06 |
| 自定义按键（低有效） | P0.07 |
| 状态 LED（低有效） | P0.08 |
| TCS34725-2 INT / SCL / SDA | P0.11 / P0.12 / P0.13 |
| UART TX / RX | P0.14 / P0.15 |
| nRESET | P0.21 |
| SWD | SWDCLK / SWDIO |

两颗 TCS34725 的固定 I2C 地址均为 `0x29`，分别挂在独立的 TWIM0 和 TWIM1 上，因此没有地址冲突。固件考虑到当前 10 kΩ 上拉，默认使用 100 kHz。

## 投板前必须修正

1. LP5907 EN 当前接地，会导致 3.3 V 稳压器关闭；常开设计应将 EN 接到 VIN。
2. nRF52832 内部 LDO 模式下，DEC4 的 C7 应为 1.0 µF X7R，当前 100 nF 不正确。
3. 内部 LDO 模式下 DEC2 应悬空，C9 应删除或标记 DNP。
4. L2、L3 必须填写明确的磁珠型号或改为 0 Ω，不能以空值进入 BOM。

## 建议优化

- INT1、INT2 各增加约 10 kΩ 外部上拉。
- 若 I2C 改为 400 kHz，建议将 SCL/SDA 上拉改为约 4.7 kΩ并验证波形。
- LED 电阻 R3=10 kΩ可能过暗，可按实际 LED 调整到 1 kΩ～2.2 kΩ。
- 32 MHz 晶振和负载电容靠近 XC1/XC2，短、对称、少过孔。
- 0.8 pF/3.9 nH 射频匹配网络应靠近 ANT 引脚，之后再按 50 Ω走到天线。
- 天线净空区域避免铜皮、测试支路和金属化孔。
- 核对两条 FPC 的 pin 1 朝向，避免连接器镜像。

原始文件位于：

- [`hardware/schematic/`](../hardware/schematic/)
- [`hardware/renders/`](../hardware/renders/)
- [`hardware/datasheets/`](../hardware/datasheets/)
