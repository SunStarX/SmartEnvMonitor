#ifndef __BSP_LCD_SPI_H
#define __BSP_LCD_SPI_H

#include "stm32f10x.h"

/**
 * LCD SPI 总线底层 (与具体屏驱动芯片无关)
 *
 * 硬件接线 (SPI1):
 *   PA5 -> SCL/SCK   (SPI1_SCK,  复用推挽)
 *   PA7 -> SDA/MOSI  (SPI1_MOSI, 复用推挽)
 *   PA6 -> MIS/MISO  (SPI1_MISO, 输入浮空, 只写屏可不接)
 *   PA4 -> CS1       (普通 GPIO, 软件片选, 低有效)
 *   PC6 -> DC        (普通 GPIO, 0=命令 1=数据/像素)
 *
 * 时序约定 (ST7789/ILI9341-SPI 等通用):
 *   一次传输: CS 拉低 -> DC=0 发命令 -> DC=1 发参数/像素 -> CS 拉高
 *   写像素流: 发 RAMWR 后 CS 保持低, 连续发 RGB565 高低字节
 */

#define LCD_SPI_INSTANCE         SPI1
#define LCD_SPI_CLK_PERIPH       RCC_APB2Periph_SPI1   /* SPI1 在 APB2 */
#define LCD_SPI_GPIOA_CLK        RCC_APB2Periph_GPIOA
#define LCD_SPI_GPIOC_CLK        RCC_APB2Periph_GPIOC

#define LCD_SPI_CS_GPIO_PORT     GPIOA
#define LCD_SPI_CS_GPIO_PIN      GPIO_Pin_4
#define LCD_SPI_DC_GPIO_PORT     GPIOC
#define LCD_SPI_DC_GPIO_PIN      GPIO_Pin_6

void LCD_SPI_Init(void);
void LCD_SPI_WriteCmd(uint8_t cmd);
void LCD_SPI_WriteCmdParams(uint8_t cmd, const uint8_t *params, uint8_t len);
void LCD_SPI_WriteDataByte(uint8_t data);
void LCD_SPI_WriteDataBytes(const uint8_t *data, uint32_t len);
void LCD_SPI_EndTransfer(void);
void LCD_SPI_StartPixelWrite(uint8_t ramwr_cmd);
void LCD_SPI_WritePixelsRGB565(const uint16_t *pixels, uint32_t count);
void LCD_SPI_FillSolidRGB565(uint32_t pixel_count, uint16_t color);

#endif
