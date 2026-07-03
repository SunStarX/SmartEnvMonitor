#ifndef __BSP_ST7789_H
#define __BSP_ST7789_H

#include "stm32f10x.h"
#include "./lcd/bsp_lcd.h"

/** ST7789 物理分辨率 (竖屏 240x320) */
#define ST7789_WIDTH           240
#define ST7789_HEIGHT          320

#define ST7789_DispWindow_X_Star    0
#define ST7789_DispWindow_Y_Star    0

/* ST7789 常用命令 (与 ILI9341 SPI 模式兼容) */
#define ST7789_CMD_SLPOUT        0x11   /* 退出睡眠 */
#define ST7789_CMD_INVON         0x21   /* 反色显示 (IPS 屏常开) */
#define ST7789_CMD_DISPON        0x29   /* 开显示 */
#define ST7789_CMD_CASET         0x2A   /* 列地址 X */
#define ST7789_CMD_RASET         0x2B   /* 行地址 Y */
#define ST7789_CMD_RAMWR         0x2C   /* 写显存 */
#define ST7789_CMD_COLMOD        0x3A   /* 像素格式 */
#define ST7789_CMD_MADCTL        0x36   /* 扫描方向 */

/** 当前逻辑宽高 (随 SetOrientation 改变, UI 用) */
extern uint16_t LCD_X_LENGTH;
extern uint16_t LCD_Y_LENGTH;
extern uint8_t LCD_SCAN_MODE;

void ST7789_Init(void);
void ST7789_Reset(void);
void ST7789_SetOrientation(uint8_t option);
void ST7789_OpenWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
void ST7789_Clear(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
void ST7789_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void ST7789_WritePixels(const uint16_t *pixels, uint32_t count);
void ST7789_StartPixelWrite(void);
void ST7789_EndWrite(void);
void ST7789_DrawRectangle(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t filled);
void ST7789_DispChar_EN(uint16_t x, uint16_t y, char c);

/** 前景/背景色与字体 (绘图 API 共用) */
void LCD_SetFont(sFONT *fonts);
sFONT *LCD_GetFont(void);
void LCD_SetBackColor(uint16_t color);
void LCD_SetTextColor(uint16_t color);
void LCD_SetColors(uint16_t textColor, uint16_t backColor);
void LCD_GetColors(uint16_t *textColor, uint16_t *backColor);

#endif
