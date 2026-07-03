#ifndef __BSP_LCD_H
#define __BSP_LCD_H

#include "stm32f10x.h"
#include "./font/fonts.h"

/** RGB565 常用颜色 (ILI9341 / ST7789 通用) */
#define WHITE       0xFFFF
#define BLACK       0x0000
#define GREY        0xF7DE
#define BLUE        0x001F
#define BLUE2       0x051F
#define RED         0xF800
#define MAGENTA     0xF81F
#define GREEN       0x07E0
#define CYAN        0x7FFF
#define YELLOW      0xFFE0
#define BRED        0xF81F
#define GRED        0xFFE0
#define GBLUE       0x07FF
#define BACKGROUND  BLACK

#endif
