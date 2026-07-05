# SmartEnvMonitor 智能环境监测站

基于 **STM32F103VE** 的室内/室外环境信息展示终端：DHT11 采集室内温湿度，ESP8266 联网获取深圳石岩 Open-Meteo 天气与 AQI，ST7789 + LVGL 显示桌面 UI。

## SmartEnvMonitor 是什么意思？

**SmartEnvMonitor** = **Smart**（智能）+ **Env**（**Env**ironment，环境）+ **Monitor**（监测）

中文名：**智能环境监测站**

| 部分 | 英文 | 含义 |
|------|------|------|
| Smart | Smart | 智能 |
| Env | Environment | 环境 |
| Monitor | Monitor | 监测 |

工程名用英文是因为 Keil / 文件名不宜用中文，且比 `STM32F103STD` 更能看出项目用途。

## 工程命名

| 名称 | 说明 |
|------|------|
| **SmartEnvMonitor** | 文件夹名 / Keil 工程名 / 固件输出名 |
| **智能环境监测站** | 中文产品名 |
| ~~STM32F103STD~~ | 旧模板文件夹名，请改掉 |

## 文件夹重命名

Cursor 占用目录时无法自动改名。请任选一种方式：

**方式 A（推荐）**：关闭 Cursor 和 Keil 后，双击项目根目录的  
`rename_to_SmartEnvMonitor.bat`

**方式 B**：资源管理器手动改名  
`E:\PROJ\STM32F103STD` → `E:\PROJ\SmartEnvMonitor`

完成后用 Cursor 打开 `SmartEnvMonitor.code-workspace`。

## 打开工程

Keil MDK 5：

```
Project/RVMDK（uv5）/SmartEnvMonitor.uvprojx
```

编译输出：`Output/SmartEnvMonitor.hex`

## 目录结构

```
SmartEnvMonitor/
├── User/                    # 应用代码 (模块化)
│   ├── app/                 # 入口 main.c
│   ├── core/                # 中断、配置、SysTick
│   ├── lcd/                 # 显示驱动 (spi/ st7789/)
│   ├── led/ usart/ dht11/ buzzer/
│   ├── wifi/                # ESP8266 + 天气 HTTP
│   ├── ui/ lvgl_port/
│   ├── tools/               # 资源生成脚本
│   └── legacy/              # 旧代码归档
├── Libraries/               # CMSIS + STM32 标准库
├── Middlewares/LVGL/        # LVGL 8.3.11
├── Project/RVMDK（uv5）/     # SmartEnvMonitor.uvprojx
├── Output/                  # SmartEnvMonitor.hex
└── Listing/
```

## 命名规范

- BSP：`bsp_<模块>.c/h`
- UI：`ui_<功能>.c/h`
- 函数：模块前缀 + 大驼峰，如 `ST7789_Init()`
- 静态变量：`s_` 前缀

设计原则：**低耦合、高内聚**

## 硬件连接

| 功能 | 引脚 |
|------|------|
| 调试 UART | USART1 PA9/PA10 |
| LCD SPI | SPI1 PA5/PA7, PA4 CS, PC6 DC |
| DHT11 | PD2 |
| ESP8266 | USART3 PB10/11, CH_PD/RST PB8/9 |
| RGB LED | PB0 G, PB1 B, PB5 R |

## 资源生成

```bash
py User/tools/gen_char_glyphs.py
py User/tools/gen_weather_icons.py
```
