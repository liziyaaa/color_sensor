# 双通道颜色采集 BLE 固件

本工程面向 nRF52832-QFAA 和两颗 TCS34725。按下 P0.07 按键后，两路传感器同步开始一次约 153.6 ms 的 RGBC 积分，结果通过自定义 BLE GATT 特征发送。

## 实际引脚

| 功能 | 引脚 |
|---|---|
| TCS34725-1 SCL / SDA / INT | P0.04 / P0.05 / P0.06 |
| 按键（低有效） | P0.07 |
| 状态 LED（低有效） | P0.08 |
| TCS34725-2 INT / SCL / SDA | P0.11 / P0.12 / P0.13 |
| UART TX / RX | P0.14 / P0.15 |
| nRESET | P0.21 |

两颗 TCS34725 的固定地址均为 `0x29`，分别挂在 TWIM0 和 TWIM1 上。考虑到当前原理图使用 10 kΩ 上拉，总线默认配置为更稳妥的 100 kHz；更换为约 4.7 kΩ 上拉并验证波形后可以调整到 400 kHz。

## LED 状态定义

| 状态 | LED 表现 | 含义 |
|---|---|---|
| 启动 | 100 ms 快闪 | 系统正在初始化 |
| 广播、未连接 | 每秒短闪一次 | 可以被手机搜索和连接 |
| 已连接、空闲 | 常亮 | BLE 已连接，可按键采集 |
| 采集中 | 100 ms 连续快闪 | 两路 RGBC 正在积分或读取 |
| 发送中 | 每秒双闪 | 正在向 BLE 协议栈提交通知 |
| 成功 | 连续短闪三次 | 两路数据正常，通知已被协议栈接受 |
| 故障 | 三短闪后停顿并重复 | 传感器、饱和、未订阅通知或发送失败 |

“发送成功”表示 `bt_gatt_notify()` 已成功接收数据。BLE Notification 本身没有应用层确认；如果手机端必须确认收到，需要后续增加应答命令或改用 Indication。

## BLE 数据格式

- 设备名：`DualColor`
- Service UUID：`d4c10001-2d65-4f51-bd0a-8f5ea7c9a001`
- Data UUID：`d4c10002-2d65-4f51-bd0a-8f5ea7c9a001`
- 特征属性：Read + Notify
- 一帧长度：20 字节，所有 16 位数值均为小端序

| 偏移 | 长度 | 内容 |
|---:|---:|---|
| 0 | 2 | 采集序号 |
| 2 | 1 | flags |
| 3 | 1 | status |
| 4 | 8 | 通道1：Clear、Red、Green、Blue |
| 12 | 8 | 通道2：Clear、Red、Green、Blue |

`flags`：bit0/1 表示通道1/2有效，bit2/3 表示通道1/2饱和，bit4 表示 BLE 已连接，bit5 表示 Notify 已启用。

`status`：0=正常，1=通道1错误，2=通道2错误，3=两路错误，4=BLE或Notify未就绪，5=发送错误，6=采集饱和。

## 构建和烧录

在安装了 nRF Connect SDK v3.4.0 的终端中执行：

```powershell
west build -b nrf52dk/nrf52832 -s D:\Desk\color_sensor\firmware\nrf52832 -d D:\Desk\color_sensor\build_firmware --pristine
west flash -d D:\Desk\color_sensor\build_firmware
```

烧录需要 J-Link/SWD。手机端可以使用 nRF Connect for Mobile，连接 `DualColor` 后找到自定义服务并启用 Data 特征的 Notify，再按下板上按键。
