/**
 * @brief  ST7789 SPI 彩屏驱动
 *
 * 依赖: bsp_lcd_spi (SPI 总线)
 * 接线: RES=PC7  BLK=3.3V (背光常亮)
 * 分辨率: 240x320, RGB565
 *
 * 初始化流程: GPIO/SPI -> 硬件复位 -> 寄存器序列 -> 设置扫描方向
 * 绘图流程: OpenWindow(CASET/RASET) -> RAMWR -> 写像素 -> EndWrite(CS↑)
 */

#include "./lcd/st7789/bsp_st7789.h"
#include "./lcd/spi/bsp_lcd_spi.h"
#include "./core/systick/bsp_SysTick.h"

#define ST7789_RES_GPIO_PORT     GPIOC
#define ST7789_RES_GPIO_PIN      GPIO_Pin_7
#define ST7789_RES_GPIO_CLK      RCC_APB2Periph_GPIOC

/* 部分模组显存 Y 起点有偏移 (如 240x240 芯贴 320 高外壳), 异常时可改 */
#define ST7789_X_OFFSET          0
#define ST7789_Y_OFFSET          20

uint16_t LCD_X_LENGTH = ST7789_WIDTH;
uint16_t LCD_Y_LENGTH = ST7789_HEIGHT;
uint8_t LCD_SCAN_MODE = 6;

static sFONT *s_font = &Font8x16;
static uint16_t s_text_color = BLACK;
static uint16_t s_back_color = WHITE;

static void ST7789_GPIO_Init(void);
static void ST7789_RegisterInit(void);
static void ST7789_SetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);

/** 配置 RES 复位脚 (PC7, 推挽输出, 高=正常工作) */
static void ST7789_GPIO_Init(void)
{
	GPIO_InitTypeDef gpio;

	RCC_APB2PeriphClockCmd(ST7789_RES_GPIO_CLK, ENABLE);
	gpio.GPIO_Pin = ST7789_RES_GPIO_PIN;
	gpio.GPIO_Mode = GPIO_Mode_Out_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(ST7789_RES_GPIO_PORT, &gpio);
	GPIO_SetBits(ST7789_RES_GPIO_PORT, ST7789_RES_GPIO_PIN);
}

/** 硬件复位: RES 低 ≥50ms -> 高, 再等 ≥120ms */
void ST7789_Reset(void)
{
	GPIO_ResetBits(ST7789_RES_GPIO_PORT, ST7789_RES_GPIO_PIN);
	Delay_ms(50);
	GPIO_SetBits(ST7789_RES_GPIO_PORT, ST7789_RES_GPIO_PIN);
	Delay_ms(120);
}

/**
 * @brief  ST7789 寄存器初始化序列
 *
 * 0x11 SLPOUT   退出睡眠, 需延时 120ms
 * 0x3A 0x55     COLMOD 16bit/pixel (RGB565)
 * 0x36 MADCTL   扫描方向 (此处暂设 0x00, 由 SetOrientation 再改)
 * 0xB2/B7/BB...  porch / VCOM / 电源时序
 * 0xE0/0xE1     正/负 Gamma 校正
 * 0x21 INVON    IPS 屏反色
 * 0x29 DISPON   开显示
 */
static void ST7789_RegisterInit(void)
{
	uint8_t p[5];
	static const uint8_t gamma_pos[] = {
		0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F, 0x54,
		0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23
	};
	static const uint8_t gamma_neg[] = {
		0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F, 0x44,
		0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23
	};

	LCD_SPI_WriteCmd(ST7789_CMD_SLPOUT);
	LCD_SPI_EndTransfer();
	Delay_ms(120);

	p[0] = 0x55;
	LCD_SPI_WriteCmdParams(ST7789_CMD_COLMOD, p, 1);

	p[0] = 0x00;
	LCD_SPI_WriteCmdParams(ST7789_CMD_MADCTL, p, 1);

	p[0] = 0x0C;
	p[1] = 0x0C;
	p[2] = 0x00;
	p[3] = 0x33;
	p[4] = 0x33;
	LCD_SPI_WriteCmdParams(0xB2, p, 5);   /* PORCTRL  porch 设置 */

	p[0] = 0x35;
	LCD_SPI_WriteCmdParams(0xB7, p, 1);   /* GCTRL */

	p[0] = 0x19;
	LCD_SPI_WriteCmdParams(0xBB, p, 1);   /* VCOMS */

	p[0] = 0x2C;
	LCD_SPI_WriteCmdParams(0xC0, p, 1);   /* LCMCTRL */

	p[0] = 0x01;
	LCD_SPI_WriteCmdParams(0xC2, p, 1);   /* VDVVRHEN */

	p[0] = 0x12;
	LCD_SPI_WriteCmdParams(0xC3, p, 1);   /* VRHS */

	p[0] = 0x20;
	LCD_SPI_WriteCmdParams(0xC4, p, 1);   /* VDVS */

	p[0] = 0x0F;
	LCD_SPI_WriteCmdParams(0xC6, p, 1);   /* FRCTRL2 帧率 */

	p[0] = 0xA4;
	p[1] = 0xA1;
	LCD_SPI_WriteCmdParams(0xD0, p, 2);   /* PWCTRL1 */

	LCD_SPI_WriteCmd(0xE0);
	LCD_SPI_WriteDataBytes(gamma_pos, 14);
	LCD_SPI_EndTransfer();

	LCD_SPI_WriteCmd(0xE1);
	LCD_SPI_WriteDataBytes(gamma_neg, 14);
	LCD_SPI_EndTransfer();

	LCD_SPI_WriteCmd(ST7789_CMD_INVON);
	LCD_SPI_EndTransfer();
	Delay_ms(10);

	LCD_SPI_WriteCmd(ST7789_CMD_DISPON);
	LCD_SPI_EndTransfer();
	Delay_ms(20);
}

/**
 * @brief  设置显存写入窗口 (CASET + RASET)
 * @param  x0,y0  起点; x1,y1  终点 (均含边界)
 */
static void ST7789_SetAddressWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
	uint8_t buf[4];

	x0 = (uint16_t)(x0 + ST7789_X_OFFSET);
	x1 = (uint16_t)(x1 + ST7789_X_OFFSET);
	y0 = (uint16_t)(y0 + ST7789_Y_OFFSET);
	y1 = (uint16_t)(y1 + ST7789_Y_OFFSET);

	buf[0] = (uint8_t)(x0 >> 8);
	buf[1] = (uint8_t)(x0 & 0xFF);
	buf[2] = (uint8_t)(x1 >> 8);
	buf[3] = (uint8_t)(x1 & 0xFF);
	LCD_SPI_WriteCmdParams(ST7789_CMD_CASET, buf, 4);

	buf[0] = (uint8_t)(y0 >> 8);
	buf[1] = (uint8_t)(y0 & 0xFF);
	buf[2] = (uint8_t)(y1 >> 8);
	buf[3] = (uint8_t)(y1 & 0xFF);
	LCD_SPI_WriteCmdParams(ST7789_CMD_RASET, buf, 4);
}

/**
 * @brief  设置显示扫描方向
 * @param  option  0~7, 与 ILI9341 GramScan 编号一致; 6=竖屏 240x320 (常用)
 *
 * MADCTL(0x36): bit7 MY, bit6 MX, bit5 MV, bit3 BGR
 *   madctl = 0x08 | (option << 5)
 * option 为偶数 -> 宽240 高320; 奇数 -> 宽320 高240
 */
void ST7789_SetOrientation(uint8_t option)
{
	uint8_t madctl;
	uint8_t p[1];

	if (option > 7)
		return;

	LCD_SCAN_MODE = option;
	madctl = (uint8_t)(0x08 | (option << 5));

	if (option % 2 == 0)
	{
		LCD_X_LENGTH = ST7789_WIDTH;
		LCD_Y_LENGTH = ST7789_HEIGHT;
	}
	else
	{
		LCD_X_LENGTH = ST7789_HEIGHT;
		LCD_Y_LENGTH = ST7789_WIDTH;
	}

	p[0] = madctl;
	LCD_SPI_WriteCmdParams(ST7789_CMD_MADCTL, p, 1);
}

/** 设置绘图窗口 (后续 RAMWR 只写该区域) */
void ST7789_OpenWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
	LCD_SPI_EndTransfer();
	ST7789_SetAddressWindow(x, y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));
}

/** 发送 RAMWR, 进入像素流 (需 ST7789_EndWrite 结束) */
void ST7789_StartPixelWrite(void)
{
	LCD_SPI_StartPixelWrite(ST7789_CMD_RAMWR);
}

/** 结束像素流, CS 拉高 */
void ST7789_EndWrite(void)
{
	LCD_SPI_EndTransfer();
}

/** 实心矩形: 开窗 + 批量填 RGB565 */
void ST7789_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
	if (w == 0 || h == 0)
		return;
	ST7789_OpenWindow(x, y, w, h);
	LCD_SPI_FillSolidRGB565((uint32_t)w * h, color);
}

/** 用当前背景色清区域 */
void ST7789_Clear(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
	ST7789_FillRect(x, y, w, h, s_back_color);
}

/** 写入 count 个 RGB565 像素 (需已 StartPixelWrite) */
void ST7789_WritePixels(const uint16_t *pixels, uint32_t count)
{
	LCD_SPI_WritePixelsRGB565(pixels, count);
}

/** 画矩形: filled=1 实心, 0 空心 (4 条边) */
void ST7789_DrawRectangle(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t filled)
{
	if (filled)
		ST7789_FillRect(x, y, w, h, s_text_color);
	else
	{
		ST7789_FillRect(x, y, w, 1, s_text_color);
		ST7789_FillRect(x, (uint16_t)(y + h - 1), w, 1, s_text_color);
		ST7789_FillRect(x, y, 1, h, s_text_color);
		ST7789_FillRect((uint16_t)(x + w - 1), y, 1, h, s_text_color);
	}
}

/**
 * @brief  显示单个 ASCII 字符 (按当前字体逐行写像素)
 */
void ST7789_DispChar_EN(uint16_t x, uint16_t y, char c)
{
	uint8_t fontLength;
	uint16_t idx;
	uint8_t *pfont;
	uint16_t rowBuf[16];
	uint16_t row;
	uint16_t col;

	if (c < ' ' || c > '~')
		return;

	idx = (uint16_t)(c - ' ');
	fontLength = (uint8_t)((s_font->Width * s_font->Height) / 8);
	pfont = (uint8_t *)&s_font->table[idx * fontLength];

	ST7789_OpenWindow(x, y, s_font->Width, s_font->Height);
	ST7789_StartPixelWrite();

	for (row = 0; row < s_font->Height; row++)
	{
		for (col = 0; col < s_font->Width; col++)
		{
			uint16_t pix = (uint16_t)(row * s_font->Width + col);
			uint8_t byteIndex = (uint8_t)(pix / 8);
			uint8_t bitIndex = (uint8_t)(pix % 8);

			if (pfont[byteIndex] & (0x80 >> bitIndex))
				rowBuf[col] = s_text_color;
			else
				rowBuf[col] = s_back_color;
		}
		ST7789_WritePixels(rowBuf, s_font->Width);
	}
	ST7789_EndWrite();
}

/** 完整初始化: SPI + 复位 + 寄存器 + 默认方向 */
void ST7789_Init(void)
{
	ST7789_GPIO_Init();
	LCD_SPI_Init();
	ST7789_Reset();
	ST7789_RegisterInit();
	ST7789_SetOrientation(LCD_SCAN_MODE);
}

void LCD_SetFont(sFONT *fonts)
{
	s_font = fonts;
}

sFONT *LCD_GetFont(void)
{
	return s_font;
}

void LCD_SetColors(uint16_t textColor, uint16_t backColor)
{
	s_text_color = textColor;
	s_back_color = backColor;
}

void LCD_GetColors(uint16_t *textColor, uint16_t *backColor)
{
	*textColor = s_text_color;
	*backColor = s_back_color;
}

void LCD_SetBackColor(uint16_t color)
{
	s_back_color = color;
}

void LCD_SetTextColor(uint16_t color)
{
	s_text_color = color;
}
