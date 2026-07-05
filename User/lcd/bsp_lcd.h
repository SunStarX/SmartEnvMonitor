/**
 * @file    bsp_lcd.h
 * @brief   LCD 模块公共定义 — RGB565 颜色常量 (ST7789 / ILI9341 通用)
 * @note    仅包含与字库无关的颜色宏，供显示驱动与 UI 引用
 */
#ifndef BSP_LCD_H
#define BSP_LCD_H

#include "stm32f10x.h"

/** RGB565 常用颜色 */
#define LCD_COLOR_WHITE      0xFFFFU
#define LCD_COLOR_BLACK      0x0000U
#define LCD_COLOR_GREY       0xF7DEU
#define LCD_COLOR_BLUE       0x001FU
#define LCD_COLOR_BLUE2      0x051FU
#define LCD_COLOR_RED        0xF800U
#define LCD_COLOR_MAGENTA    0xF81FU
#define LCD_COLOR_GREEN      0x07E0U
#define LCD_COLOR_CYAN       0x7FFFU
#define LCD_COLOR_YELLOW     0xFFE0U
#define LCD_COLOR_BACKGROUND LCD_COLOR_BLACK

/* 兼容旧工程命名 */
#define WHITE       LCD_COLOR_WHITE
#define BLACK       LCD_COLOR_BLACK
#define GREY        LCD_COLOR_GREY
#define BLUE        LCD_COLOR_BLUE
#define BLUE2       LCD_COLOR_BLUE2
#define RED         LCD_COLOR_RED
#define MAGENTA     LCD_COLOR_MAGENTA
#define GREEN       LCD_COLOR_GREEN
#define CYAN        LCD_COLOR_CYAN
#define YELLOW      LCD_COLOR_YELLOW
#define BRED        LCD_COLOR_MAGENTA
#define GRED        LCD_COLOR_YELLOW
#define GBLUE       LCD_COLOR_CYAN
#define BACKGROUND  LCD_COLOR_BACKGROUND

#endif /* BSP_LCD_H */
