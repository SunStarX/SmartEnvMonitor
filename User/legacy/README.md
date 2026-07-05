# legacy 归档区

本目录存放 **SmartEnvMonitor 当前版本不再使用** 的代码，保留供学习参考。

| 子目录 | 原用途 | 弃用原因 |
|--------|--------|----------|
| `ili9341/` | FSMC 8080 驱动 ILI9341 | 已改用 ST7789 SPI |
| `sd_storage/` | SDIO + FatFs + tjpgd | 天气 UI 不需要 SD 卡 |
| `fonts_baremetal/` | 裸机 ASCII/GBK 点阵 | UI 已用 LVGL 字体 |
| `ui_astronaut/` | 宇航员 GIF 动画 | Flash 占用大，UI 暂不使用 |

**请勿** 将 legacy 内文件加入 SmartEnvMonitor.uvprojx，除非明确要恢复旧功能。
