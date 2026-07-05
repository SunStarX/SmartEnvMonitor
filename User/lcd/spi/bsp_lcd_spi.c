/**
 * @brief  LCD SPI 总线底层驱动
 *
 * 负责 SPI1 硬件初始化与 CS/DC 时序, 上层 ST7789 等芯片驱动通过本模块发命令和像素。
 * SPI 寄存器: CR1(模式/分频) DR(数据) SR(TXE/RXNE/BSY)
 */

#include "./lcd/spi/bsp_lcd_spi.h"

/* CS 当前是否为低 (一次命令/像素流进行中) */
static uint8_t s_cs_active = 0;
/* 是否处于 RAMWR 像素流 (CS 低 + DC=1, 连续写 RGB565) */
static uint8_t s_pixel_stream = 0;

static void LCD_SPI_CS_Low(void)
{
	GPIO_ResetBits(LCD_SPI_CS_GPIO_PORT, LCD_SPI_CS_GPIO_PIN);
	s_cs_active = 1;
}

static void LCD_SPI_CS_High(void)
{
	GPIO_SetBits(LCD_SPI_CS_GPIO_PORT, LCD_SPI_CS_GPIO_PIN);
	s_cs_active = 0;
	s_pixel_stream = 0;
}

/** 单字节 SPI 收发 (全双工, 读 MISO 丢弃) */
static uint8_t LCD_SPI_WriteByte(uint8_t byte)
{
	while (SPI_I2S_GetFlagStatus(LCD_SPI_INSTANCE, SPI_I2S_FLAG_TXE) == RESET)
		;
	SPI_I2S_SendData(LCD_SPI_INSTANCE, byte);
	while (SPI_I2S_GetFlagStatus(LCD_SPI_INSTANCE, SPI_I2S_FLAG_RXNE) == RESET)
		;
	return (uint8_t)SPI_I2S_ReceiveData(LCD_SPI_INSTANCE);
}

/** 批量写 SPI (只等 TXE/BSY, 最后清空 RX, 比逐字节等 RXNE 更快) */
static void LCD_SPI_WriteBuffer(const uint8_t *data, uint32_t len)
{
	uint32_t i;

	for (i = 0; i < len; i++)
	{
		while (SPI_I2S_GetFlagStatus(LCD_SPI_INSTANCE, SPI_I2S_FLAG_TXE) == RESET)
			;
		SPI_I2S_SendData(LCD_SPI_INSTANCE, data[i]);
	}
	while (SPI_I2S_GetFlagStatus(LCD_SPI_INSTANCE, SPI_I2S_FLAG_BSY) != RESET)
		;
	while (SPI_I2S_GetFlagStatus(LCD_SPI_INSTANCE, SPI_I2S_FLAG_RXNE) != RESET)
		(void)SPI_I2S_ReceiveData(LCD_SPI_INSTANCE);
}

/**
 * @brief  初始化 SPI1 + CS/DC 引脚
 *
 * SPI1->CR1:
 *   CPOL=0 CPHA=0 -> Mode 0 (ST7789 常用)
 *   BR[2:0]=001  -> 分频 2, APB2=72MHz 时 SCK≈36MHz
 *   SPE=1        -> 使能 SPI
 * PA4/PC6 配置为推挽输出, 软件控制 CS/DC
 */
void LCD_SPI_Init(void)
{
	GPIO_InitTypeDef gpio;
	SPI_InitTypeDef spi;

	RCC_APB2PeriphClockCmd(LCD_SPI_GPIOA_CLK | LCD_SPI_GPIOC_CLK | LCD_SPI_CLK_PERIPH, ENABLE);

	gpio.GPIO_Pin = GPIO_Pin_5 | GPIO_Pin_7;
	gpio.GPIO_Mode = GPIO_Mode_AF_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &gpio);

	gpio.GPIO_Pin = GPIO_Pin_6;
	gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOA, &gpio);

	gpio.GPIO_Pin = LCD_SPI_CS_GPIO_PIN;
	gpio.GPIO_Mode = GPIO_Mode_Out_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(LCD_SPI_CS_GPIO_PORT, &gpio);

	gpio.GPIO_Pin = LCD_SPI_DC_GPIO_PIN;
	gpio.GPIO_Mode = GPIO_Mode_Out_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(LCD_SPI_DC_GPIO_PORT, &gpio);

	GPIO_SetBits(LCD_SPI_CS_GPIO_PORT, LCD_SPI_CS_GPIO_PIN);
	GPIO_SetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);

	SPI_I2S_DeInit(LCD_SPI_INSTANCE);
	spi.SPI_Direction = SPI_Direction_2Lines_FullDuplex;
	spi.SPI_Mode = SPI_Mode_Master;
	spi.SPI_DataSize = SPI_DataSize_8b;
	spi.SPI_CPOL = SPI_CPOL_Low;
	spi.SPI_CPHA = SPI_CPHA_1Edge;
	spi.SPI_NSS = SPI_NSS_Soft;
	spi.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_2;
	spi.SPI_FirstBit = SPI_FirstBit_MSB;
	spi.SPI_CRCPolynomial = 7;
	SPI_Init(LCD_SPI_INSTANCE, &spi);
	SPI_Cmd(LCD_SPI_INSTANCE, ENABLE);
}

/** 结束当前 SPI 传输 (CS 拉高) */
void LCD_SPI_EndTransfer(void)
{
	if (s_cs_active)
		LCD_SPI_CS_High();
}

/**
 * @brief  写 1 条命令 (CS↓ DC=0 发 cmd, 不自动 CS↑, 便于连续发参数)
 */
void LCD_SPI_WriteCmd(uint8_t cmd)
{
	LCD_SPI_EndTransfer();
	LCD_SPI_CS_Low();
	GPIO_ResetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);
	LCD_SPI_WriteByte(cmd);
}

/**
 * @brief  写命令 + 若干 8bit 参数 (同一 CS 周期内完成)
 */
void LCD_SPI_WriteCmdParams(uint8_t cmd, const uint8_t *params, uint8_t len)
{
	uint8_t i;

	LCD_SPI_WriteCmd(cmd);
	GPIO_SetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);
	for (i = 0; i < len; i++)
		LCD_SPI_WriteByte(params[i]);
	LCD_SPI_CS_High();
}

/** 写 1 字节参数/数据 (8bit) */
void LCD_SPI_WriteDataByte(uint8_t data)
{
	if (!s_cs_active)
	{
		LCD_SPI_CS_Low();
		GPIO_SetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);
	}
	else if (!s_pixel_stream)
		GPIO_SetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);
	LCD_SPI_WriteByte(data);
}

/** 连续写多字节参数 (CS 保持低, 调用方负责 EndTransfer) */
void LCD_SPI_WriteDataBytes(const uint8_t *data, uint32_t len)
{
	uint32_t i;

	if (!s_cs_active)
	{
		LCD_SPI_CS_Low();
		GPIO_SetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);
	}
	for (i = 0; i < len; i++)
		LCD_SPI_WriteByte(data[i]);
}

/**
 * @brief  开始像素写入 (发 RAMWR, 之后 CS 保持低、DC=1)
 * @param  ramwr_cmd  写显存命令, ST7789 为 0x2C
 */
void LCD_SPI_StartPixelWrite(uint8_t ramwr_cmd)
{
	if (!s_cs_active)
	{
		LCD_SPI_CS_Low();
		GPIO_ResetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);
		LCD_SPI_WriteByte(ramwr_cmd);
	}
	GPIO_SetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);
	s_pixel_stream = 1;
}

/**
 * @brief  批量写 RGB565 像素 (高字节在前, 需已 StartPixelWrite 或内部自动拉 CS)
 */
void LCD_SPI_WritePixelsRGB565(const uint16_t *pixels, uint32_t count)
{
	uint32_t i;
	uint8_t buf[32];
	uint32_t bi = 0;

	if (count == 0)
		return;

	if (!s_cs_active || !s_pixel_stream)
	{
		LCD_SPI_CS_Low();
		GPIO_SetBits(LCD_SPI_DC_GPIO_PORT, LCD_SPI_DC_GPIO_PIN);
	}

	for (i = 0; i < count; i++)
	{
		buf[bi++] = (uint8_t)(pixels[i] >> 8);
		buf[bi++] = (uint8_t)(pixels[i] & 0xFF);
		if (bi >= 32)
		{
			LCD_SPI_WriteBuffer(buf, bi);
			bi = 0;
		}
	}
	if (bi > 0)
		LCD_SPI_WriteBuffer(buf, bi);
}

/**
 * @brief  纯色填充 (假定窗口已设好, 内部发 RAMWR 后批量写相同 RGB565)
 * @note   调用前需由上层 ST7789_OpenWindow 设定 CASET/RASET
 */
void LCD_SPI_FillSolidRGB565(uint32_t pixel_count, uint16_t color)
{
	static uint8_t chunk[64];
	uint32_t pixels;
	uint32_t i;
	uint8_t hi = (uint8_t)(color >> 8);
	uint8_t lo = (uint8_t)(color & 0xFF);

	for (i = 0; i < 32; i++)
	{
		chunk[i * 2] = hi;
		chunk[i * 2 + 1] = lo;
	}

	LCD_SPI_StartPixelWrite(0x2C);

	while (pixel_count >= 32)
	{
		LCD_SPI_WriteBuffer(chunk, 64);
		pixel_count -= 32;
	}
	if (pixel_count > 0)
	{
		pixels = pixel_count;
		for (i = 0; i < pixels; i++)
		{
			chunk[i * 2] = hi;
			chunk[i * 2 + 1] = lo;
		}
		LCD_SPI_WriteBuffer(chunk, (uint32_t)(pixels * 2));
	}
	LCD_SPI_CS_High();
}
