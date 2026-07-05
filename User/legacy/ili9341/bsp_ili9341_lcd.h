#ifndef __BSP_ILI9341_LCD_H
#define __BSP_ILI9341_LCD_H

#include "stm32f10x.h"
#include "./font/fonts.h"
#include "./lcd/bsp_lcd.h"

/***************************************************************************************
2^26 =0X0400 0000 = 64MB,每个 BANK 有4*64MB = 256MB
64MB:FSMC_Bank1_NORSRAM1:0X6000 0000 ~ 0X63FF FFFF
FSMC_A16 接LCD的DC(寄存器/数据选择)脚
寄存器基地址 = 0X60000000
RAM基地址 = 0X60020000 = 0X60000000+2^16*2 = 0X60000000 + 0X20000 = 0X60020000
****************************************************************************************/

#define FSMC_Addr_ILI9341_CMD         ((uint32_t)0x60000000)
#define FSMC_Addr_ILI9341_DATA        ((uint32_t)0x60020000)
#define FSMC_Bank1_NORSRAMx           FSMC_Bank1_NORSRAM1

#define ILI9341_CS_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_CS_PORT               GPIOD
#define ILI9341_CS_PIN                GPIO_Pin_7

#define ILI9341_DC_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_DC_PORT               GPIOD
#define ILI9341_DC_PIN                GPIO_Pin_11

#define ILI9341_WR_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_WR_PORT               GPIOD
#define ILI9341_WR_PIN                GPIO_Pin_5

#define ILI9341_RD_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_RD_PORT               GPIOD
#define ILI9341_RD_PIN                GPIO_Pin_4

#define ILI9341_RST_CLK               RCC_APB2Periph_GPIOE
#define ILI9341_RST_PORT              GPIOE
#define ILI9341_RST_PIN               GPIO_Pin_1

#define ILI9341_BK_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_BK_PORT               GPIOD
#define ILI9341_BK_PIN                GPIO_Pin_12

#define ILI9341_D0_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_D0_PORT               GPIOD
#define ILI9341_D0_PIN                GPIO_Pin_14
#define ILI9341_D1_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_D1_PORT               GPIOD
#define ILI9341_D1_PIN                GPIO_Pin_15
#define ILI9341_D2_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_D2_PORT               GPIOD
#define ILI9341_D2_PIN                GPIO_Pin_0
#define ILI9341_D3_CLK                RCC_APB2Periph_GPIOD
#define ILI9341_D3_PORT               GPIOD
#define ILI9341_D3_PIN                GPIO_Pin_1
#define ILI9341_D4_CLK                RCC_APB2Periph_GPIOE
#define ILI9341_D4_PORT               GPIOE
#define ILI9341_D4_PIN                GPIO_Pin_7
#define ILI9341_D5_CLK                RCC_APB2Periph_GPIOE
#define ILI9341_D5_PORT               GPIOE
#define ILI9341_D5_PIN                GPIO_Pin_8
#define ILI9341_D6_CLK                RCC_APB2Periph_GPIOE
#define ILI9341_D6_PORT               GPIOE
#define ILI9341_D6_PIN                GPIO_Pin_9
#define ILI9341_D7_CLK                RCC_APB2Periph_GPIOE
#define ILI9341_D7_PORT               GPIOE
#define ILI9341_D7_PIN                GPIO_Pin_10
#define ILI9341_D8_CLK                RCC_APB2Periph_GPIOE
#define ILI9341_D8_PORT               GPIOE
#define ILI9341_D8_PIN                GPIO_Pin_11
#define ILI9341_D9_CLK                RCC_APB2Periph_GPIOE
#define ILI9341_D9_PORT               GPIOE
#define ILI9341_D9_PIN                GPIO_Pin_12
#define ILI9341_D10_CLK               RCC_APB2Periph_GPIOE
#define ILI9341_D10_PORT              GPIOE
#define ILI9341_D10_PIN               GPIO_Pin_13
#define ILI9341_D11_CLK               RCC_APB2Periph_GPIOE
#define ILI9341_D11_PORT              GPIOE
#define ILI9341_D11_PIN               GPIO_Pin_14
#define ILI9341_D12_CLK               RCC_APB2Periph_GPIOE
#define ILI9341_D12_PORT              GPIOE
#define ILI9341_D12_PIN               GPIO_Pin_15
#define ILI9341_D13_CLK               RCC_APB2Periph_GPIOD
#define ILI9341_D13_PORT              GPIOD
#define ILI9341_D13_PIN               GPIO_Pin_8
#define ILI9341_D14_CLK               RCC_APB2Periph_GPIOD
#define ILI9341_D14_PORT              GPIOD
#define ILI9341_D14_PIN               GPIO_Pin_9
#define ILI9341_D15_CLK               RCC_APB2Periph_GPIOD
#define ILI9341_D15_PORT              GPIOD
#define ILI9341_D15_PIN               GPIO_Pin_10

#define ILI9341_DispWindow_X_Star     0
#define ILI9341_DispWindow_Y_Star     0
#define ILI9341_LESS_PIXEL            240
#define ILI9341_MORE_PIXEL            320

extern uint16_t LCD_X_LENGTH;
extern uint16_t LCD_Y_LENGTH;
extern uint8_t LCD_SCAN_MODE;

#define CMD_SetCoordinateX            0x2A
#define CMD_SetCoordinateY            0x2B
#define CMD_SetPixel                  0x2C

void ILI9341_Init(void);
void ILI9341_Rst(void);
void ILI9341_BackLed_Control(FunctionalState enumState);
void ILI9341_GramScan(uint8_t ucOtion);
void ILI9341_OpenWindow(uint16_t usX, uint16_t usY, uint16_t usWidth, uint16_t usHeight);
void ILI9341_Clear(uint16_t usX, uint16_t usY, uint16_t usWidth, uint16_t usHeight);
void ILI9341_SetPointPixel(uint16_t usX, uint16_t usY);
uint16_t ILI9341_GetPointPixel(uint16_t usX, uint16_t usY);
void ILI9341_DrawLine(uint16_t usX1, uint16_t usY1, uint16_t usX2, uint16_t usY2);
void ILI9341_DrawRectangle(uint16_t usX_Start, uint16_t usY_Start, uint16_t usWidth,
                           uint16_t usHeight, uint8_t ucFilled);
void ILI9341_DrawCircle(uint16_t usX_Center, uint16_t usY_Center, uint16_t usRadius, uint8_t ucFilled);
void ILI9341_DispChar_EN(uint16_t usX, uint16_t usY, const char cChar);
void ILI9341_DispStringLine_EN(uint16_t line, char *pStr);
void ILI9341_DispString_EN(uint16_t usX, uint16_t usY, char *pStr);
void ILI9341_DispString_EN_YDir(uint16_t usX, uint16_t usY, char *pStr);

void LCD_SetFont(sFONT *fonts);
sFONT *LCD_GetFont(void);
void LCD_ClearLine(uint16_t Line);
void LCD_SetBackColor(uint16_t Color);
void LCD_SetTextColor(uint16_t Color);
void LCD_SetColors(uint16_t TextColor, uint16_t BackColor);
void LCD_GetColors(uint16_t *TextColor, uint16_t *BackColor);

void ILI9341_Write_Cmd(uint16_t usCmd);
void ILI9341_Write_Data(uint16_t usData);
uint16_t ILI9341_Read_Data(void);

#endif
