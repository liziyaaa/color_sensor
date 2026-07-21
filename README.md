# DualColor 双通道颜色采集系统

基于 nRF52832 和两颗 TCS34725 的双通道颜色采集系统。按下板载按键后，两路传感器同步采集 RGBC 数据，通过 Bluetooth Low Energy 发送到浏览器上位机。

[打开在线上位机](https://liziyaaa.github.io/color_sensor/) · [固件说明](firmware/nrf52832/README.md) · [BLE 协议](docs/ble-protocol.md) · [硬件审查](docs/hardware-review.md)

![PCB 3D 预览](hardware/renders/pcb_3d_top.png)

## 仓库结构

```text
color_sensor/
├─ firmware/
│  ├─ nrf52832/       Zephyr / nRF Connect SDK 固件源码
│  └─ prebuilt/       已编译 HEX 固件
├─ hardware/
│  ├─ schematic/      原理图 SVG
│  ├─ renders/        PCB 布局与 3D 预览
│  └─ datasheets/     芯片数据手册
├─ web/               GitHub Pages Web Bluetooth 上位机
├─ docs/              协议和硬件审查文档
└─ .github/workflows/ GitHub Pages 自动部署
```

## 已实现功能

- 两颗固定地址 `0x29` 的 TCS34725 分别使用 TWIM0 和 TWIM1
- 板载按键触发双通道采集
- 自定义 BLE GATT Service，以 20 字节 Notification 发送双通道 RGBC
- 单颗状态 LED 显示广播、连接、采集、发送、成功和故障
- GitHub Pages 上位机直接通过 Web Bluetooth 连接设备
- 双通道颜色色块、RGBC 原始值、归一化曲线、颜色差异和历史色块
- 原始 BLE 数据日志、复制、清空和 CSV 导出
- 无硬件时可使用网页“演示模式”检查界面

## 快速开始

1. 使用预编译固件 [`firmware/prebuilt/dual_color_ble.hex`](firmware/prebuilt/dual_color_ble.hex)，或参考固件目录重新编译。
2. 使用 SWD/J-Link 将固件烧录到 nRF52832。
3. 使用支持 Web Bluetooth 的桌面版 Chrome 或 Edge 打开在线上位机。
4. 点击“连接设备”，选择 `DualColor`，然后按下板载采集按键。

> Web Bluetooth 需要 HTTPS 或 localhost，并需要用户点击按钮授权。页面显示的色块是由原始传感器数据归一化得到的近似颜色，不替代经过标定的色度测量结果。

## 固件构建状态

固件已在 nRF Connect SDK v3.4.0 / Zephyr 4.4.0 下通过编译：

- FLASH：158,248 B / 512 KB
- RAM：24,436 B / 64 KB
- 构建目标：`nrf52dk/nrf52832`

## 硬件提醒

原理图审查发现 LP5907 EN、nRF52832 DEC4/DEC2 等投板前必须修正项。请先阅读[硬件审查记录](docs/hardware-review.md)，不要直接使用未修正版生产。
