#ifndef __UI_FONT_CN_H
#define __UI_FONT_CN_H

#include "stm32f10x.h"

#define CN_W  16
#define CN_H  16

void CN_DrawChar(uint16_t x, uint16_t y, uint16_t gbk);
void CN_DrawString(uint16_t x, uint16_t y, const char *str);
void CN_DrawStringMixed(uint16_t x, uint16_t y, const char *str);

#endif
