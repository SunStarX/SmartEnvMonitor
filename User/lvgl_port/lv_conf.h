/**
 * LVGL 配置 — STM32F103VE + ST7789 240x320 RGB565
 * 内存紧张: 禁用多余控件, 减小 LV_MEM, 配合 partial buffer 使用
 */
#if 1 /* 启用本文件 */

#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/* Keil ARM Compiler 5 兼容 (若未开 C99 则 fallback) */
#if defined(__CC_ARM) && !defined(__GNUC__)
#ifndef inline
#define inline __inline
#endif
#endif

/* 在包含路径中加入 User/lvgl_port, 并定义 LV_CONF_INCLUDE_SIMPLE */
#define LV_COLOR_DEPTH     16
#define LV_COLOR_16_SWAP   0
/* 图标/缺字图 RGB565 透明色为品红 0xF81F；lv_color_hex 须传 RGB888 0xFF00FF */
#define LV_COLOR_CHROMA_KEY lv_color_hex(0xFF00FF)

#define LV_MEM_CUSTOM      0
#define LV_MEM_SIZE        (18U * 1024U)
#define LV_MEM_BUF_MAX_NUM 16
#define LV_MEMCPY_MEMSET_STD 1

#define LV_DISP_DEF_REFR_PERIOD   33
#define LV_INDEV_DEF_READ_PERIOD  33
#define LV_TICK_CUSTOM            0

#define LV_DPI_DEF                130
#define LV_DRAW_COMPLEX           1

#define LV_USE_GPU                0
#define LV_USE_GPU_STM32_DMA2D    0

#define LV_USE_LOG                0

#define LV_USE_ASSERT_NULL        1
#define LV_USE_ASSERT_MALLOC      1
#define LV_USE_ASSERT_STYLE       0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ         0

#define LV_USE_USER_DATA          0
#define LV_ENABLE_GC              0

/* 字体 */
#define LV_FONT_MONTSERRAT_8      0
#define LV_FONT_MONTSERRAT_10     0
#define LV_FONT_MONTSERRAT_12     0
#define LV_FONT_MONTSERRAT_14     1
#define LV_FONT_MONTSERRAT_16     1
#define LV_FONT_MONTSERRAT_18     0
#define LV_FONT_MONTSERRAT_20     1
#define LV_FONT_MONTSERRAT_22     0
#define LV_FONT_MONTSERRAT_24     0
#define LV_FONT_MONTSERRAT_26     0
#define LV_FONT_MONTSERRAT_28     0
#define LV_FONT_MONTSERRAT_30     0
#define LV_FONT_MONTSERRAT_32     0
#define LV_FONT_MONTSERRAT_34     0
#define LV_FONT_MONTSERRAT_36     0
#define LV_FONT_MONTSERRAT_38     0
#define LV_FONT_MONTSERRAT_40     0
#define LV_FONT_MONTSERRAT_42     0
#define LV_FONT_MONTSERRAT_44     0
#define LV_FONT_MONTSERRAT_46     0
#define LV_FONT_SIMSUN_16_CJK     1
#define LV_FONT_MONTSERRAT_48     0
#define LV_FONT_DEFAULT           &lv_font_montserrat_14

#define LV_USE_FONT_COMPRESSED    0
#define LV_USE_FONT_SUBPX         0

#define LV_TXT_ENC                LV_TXT_ENC_UTF8
#define LV_TXT_BREAK_CHARS        " ,.;:-_"
#define LV_TXT_LINE_BREAK_LONG_LEN 0

/* 控件 — 只开界面需要的 */
#define LV_USE_ARC         0
#define LV_USE_BAR         1
#define LV_USE_BTN         0
#define LV_USE_BTNMATRIX   0
#define LV_USE_CANVAS      0
#define LV_USE_CHECKBOX    0
#define LV_USE_DROPDOWN    0
#define LV_USE_IMG         1
#define LV_USE_LABEL       1
#define LV_USE_LINE        0
#define LV_USE_ROLLER      0
#define LV_USE_SLIDER      0
#define LV_USE_SWITCH      0
#define LV_USE_TEXTAREA    0
#define LV_USE_TABLE       0

/* extra 组件 — 未使用则关闭, 避免与基础控件配置冲突 */
#define LV_USE_ANIMIMG     0
#define LV_USE_CALENDAR    0
#define LV_USE_CHART       0
#define LV_USE_COLORWHEEL  0
#define LV_USE_IMGBTN      0
#define LV_USE_KEYBOARD    0
#define LV_USE_LED         0
#define LV_USE_LIST        0
#define LV_USE_MENU        0
#define LV_USE_METER       0
#define LV_USE_MSGBOX      0
#define LV_USE_SPAN        0
#define LV_USE_SPINBOX     0
#define LV_USE_SPINNER     0
#define LV_USE_TABVIEW     0
#define LV_USE_TILEVIEW    0
#define LV_USE_WIN         0

#define LV_USE_FLEX        1
#define LV_USE_GRID        0

#define LV_USE_ANIM        1
#define LV_USE_GROUP       0
#define LV_USE_FILESYSTEM  0

#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR  0

/* extras 尽量关 */
#define LV_USE_FS_STDIO    0
#define LV_USE_FS_POSIX    0
#define LV_USE_FS_WIN32    0
#define LV_USE_FS_FATFS    0
#define LV_USE_PNG         0
#define LV_USE_BMP         0
#define LV_USE_SJPG        0
#define LV_USE_GIF         0
#define LV_USE_QRCODE      0
#define LV_USE_FREETYPE    0
#define LV_USE_RLOTTIE     0
#define LV_USE_FFMPEG      0
#define LV_USE_SNAPSHOT    0

#define LV_BUILD_EXAMPLES  0

/* 主题 */
#define LV_USE_THEME_DEFAULT    1
#define LV_THEME_DEFAULT_DARK   1
#define LV_THEME_DEFAULT_GROW   0

#define LV_USE_THEME_BASIC      0
#define LV_USE_THEME_MONO       0

#endif /* LV_CONF_H */

#endif /* 启用 */
