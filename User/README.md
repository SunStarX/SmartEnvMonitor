# User 应用层说明



本目录为 SmartEnvMonitor 工程全部用户代码，按功能分子目录，便于学习与维护。



## 分层关系



```

app/main.c

  ├── core/systick     毫秒延时

  ├── usart            printf 日志

  ├── lcd/st7789       物理显示

  ├── lvgl_port        LVGL 适配

  ├── ui               界面逻辑

  ├── dht11            室内传感器

  ├── wifi/            网络模块 (见 wifi/README.md 四层结构)

  ├── led              状态指示

  └── core/stm32f10x_it  中断入口

```



## 各文件夹



| 目录 | 说明 |

|------|------|

| `app/` | 程序入口，只做模块初始化与主循环调度 |

| `core/` | 芯片级公共代码 (中断、conf、SysTick) |

| `lcd/spi/` | SPI 总线读写，与具体面板无关 |

| `lcd/st7789/` | ST7789 指令、开窗、像素刷写 |

| `led/` | GPIO 控制 RGB |

| `usart/` | USART1 115200 调试口 |

| `dht11/` | 单总线协议读温湿度 |

| `wifi/` | 网络四层：hal → protocol → service → app（详见 `wifi/README.md`） |

| `ui/` | LVGL 屏幕与 bitmap 资源 |

| `lvgl_port/` | 显示 flush、tick |

| `tools/` | Python 资源生成脚本 (`gen_char_glyphs.py`, `gen_weather_icons.py`) |



## 修改 UI 时



1. 改布局: `ui/ui_desktop_tv.c`

2. 缺字: 编辑 `tools/gen_char_glyphs.py` 后重新生成

3. 天气图标: `tools/gen_weather_icons.py`



## Include 写法



工程 Include 路径含 `User` 与 `User/core`，推荐：



```c

#include "./lcd/st7789/bsp_st7789.h"

#include "./core/systick/bsp_SysTick.h"

#include "./wifi/wifi_manager.h"   /* WiFi 只引用应用层头文件 */

```


