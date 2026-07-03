/**
  * @brief   DHT11 温湿度中文界面
  * 传感器数据线: PD2
  * 显示屏: ST7789 SPI (bsp_lcd_spi + bsp_st7789)
  */

#include "stm32f10x.h"
#include "./lcd/bsp_st7789.h"
#include "./usart/bsp_usart.h"
#include "./led/bsp_led.h"
#include "./SysTick/bsp_SysTick.h"
#include "./dht11/bsp_dht11.h"
#include "./buzzer/bsp_buzzer.h"
#include "./font/ui_font_cn.h"
#include "./font/fonts.h"
#include "./wifi/wifi_manager.h"
#include "./wifi/bsp_esp8266.h"
#include <stdio.h>
#include <string.h>

#define UI_SAFE_M      28
#define UI_CORNER_PAD  4
#define UI_CARD_GAP    4
#define UI_INNER_PAD   8
#define UI_TIME_BAR_H  52
#define UI_BAR_X       (UI_SAFE_M + UI_CORNER_PAD + UI_INNER_PAD)
#define UI_BAR_Y1      (UI_SAFE_M + 4)
#define UI_BAR_Y2      (UI_SAFE_M + 20)
#define UI_BAR_Y3      (UI_SAFE_M + 36)
#define UI_TEXT_MAX_W  (uint16_t)(LCD_X_LENGTH - 2U * (UI_SAFE_M + UI_CORNER_PAD) - 2U * UI_INNER_PAD)
#define UI_BG          0x2124
#define UI_CARD        0x2945
#define UI_CARD_DARK   0x18C3
#define UI_BORDER      0x4A69
#define UI_TEMP        0xFD20
#define UI_HUMI        0x2D7F
#define UI_OK          0x0668
#define UI_WARN        0xFD60
#define UI_DANGER      0xFA80
#define UI_SUB         0x9492

#define UI_X           (UI_SAFE_M + UI_CORNER_PAD)
#define UI_Y           (UI_SAFE_M + UI_TIME_BAR_H + UI_CARD_GAP)
#define UI_W           (uint16_t)(LCD_X_LENGTH - 2U * (UI_SAFE_M + UI_CORNER_PAD))
#define UI_H           (uint16_t)(LCD_Y_LENGTH - UI_Y - UI_SAFE_M)
#define UI_VAL_H       130
#define UI_TIP_Y       (UI_Y + UI_VAL_H + 1)
#define UI_TIP_H       (UI_H - UI_VAL_H - 1)
#define UI_HALF_W      (UI_W / 2)
#define UI_L_X         UI_X
#define UI_R_X         (UI_X + UI_HALF_W)
#define UI_MID_X       (UI_X + UI_HALF_W)

#define UI_NUM_CHW     24
#define UI_NUM_CHH     32
#define UI_NUM_ROW_H   UI_NUM_CHH
#define UI_LBL_Y       (UI_Y + 8)
#define UI_NUM_Y       (UI_Y + 8 + CN_H + 4)
#define UI_UNIT_GAP    4
#define UI_UNIT_DY     34

#define UI_TIP_GAP     4
#define UI_TIP_MAX_L   2

#define HUMI_LOW_WARN    30
#define HUMI_HIGH_WARN   70
#define HUMI_HIGH_DANGER 85

#define STR_TEMP       "\xCE\xC2\xB6\xC8"
#define STR_HUMI       "\xCA\xAA\xB6\xC8"
#define STR_ERR1       "\xB4\xAB\xB8\xD0\xC6\xF7\xD2\xEC\xB3\xA3"
#define STR_ERR2       "\xBC\xEC\xB2\xE9 PD2 \xBD\xD3\xCF\xDF"
#define STR_UNIT_T     "\xB6\xC8"
#define STR_COMFORT    "\xBB\xB7\xBE\xB3\xCA\xE6\xCA\xCA"
#define STR_HUMI_HIGH1 "\xCA\xAA\xB6\xC8\xC6\xAB\xB8\xDF"
#define STR_HUMI_HIGH2 "\xC7\xEB\xD7\xA2\xD2\xE2\xCD\xA8\xB7\xE7"
#define STR_DANGER1    "\xCA\xAA\xB6\xC8\xB9\xFD\xB8\xDF"
#define STR_DANGER2    "\xD3\xD0\xBA\xA6\xBD\xA1\xBF\xB5"
#define STR_DANGER3    "\xC7\xEB\xBC\xB0\xCA\xB1\xB3\xFD\xCA\xAA"
#define STR_DANGER4    "\xCD\xA8\xB7\xE7\xB3\xFD\xCA\xAA"
#define STR_HUMI_LOW1  "\xCA\xAA\xB6\xC8\xB9\xFD\xB5\xCD"
#define STR_HUMI_LOW2  "\xD2\xD7\xB8\xD0\xB2\xBB\xCA\xCA"
static uint16_t UI_CenterX(uint16_t areaX, uint16_t areaW, uint16_t textW)
{
	return (uint16_t)(areaX + (areaW - textW) / 2);
}

static uint16_t UI_CnStringWidth(const char *str)
{
	uint16_t w = 0;

	while (str != NULL && *str != '\0')
	{
		if ((uint8_t)*str <= 126U)
		{
			w = (uint16_t)(w + Font8x16.Width);
			str++;
		}
		else
		{
			w = (uint16_t)(w + CN_W);
			str += 2;
		}
	}
	return w;
}

static void UI_DrawCnCentered(uint16_t areaX, uint16_t areaW, uint16_t y, const char *str)
{
	uint16_t textW;
	uint16_t x;
	uint16_t minX;
	uint16_t maxX;

	if (str == NULL)
		return;

	textW = UI_CnStringWidth(str);
	x = UI_CenterX(areaX, areaW, textW);
	minX = (uint16_t)(areaX + UI_INNER_PAD);
	maxX = (uint16_t)(areaX + areaW - UI_INNER_PAD - textW);
	if (x < minX)
		x = minX;
	if (x > maxX)
		x = maxX;
	CN_DrawString(x, y, str);
}

static uint16_t UI_TipLineY(uint8_t lineCount, uint8_t lineIndex)
{
	uint16_t blockH;
	uint16_t y0;
	uint16_t usableH;
	uint8_t maxLines;

	usableH = (uint16_t)(UI_TIP_H - 2U * UI_INNER_PAD);
	maxLines = (uint8_t)(usableH / (CN_H + UI_TIP_GAP));
	if (maxLines < 1U)
		maxLines = 1U;
	if (lineCount > maxLines)
		lineCount = maxLines;
	if (lineCount < 1U)
		lineCount = 1U;
	if (lineIndex >= lineCount)
		lineIndex = (uint8_t)(lineCount - 1U);

	blockH = (uint16_t)(lineCount * CN_H + (lineCount - 1U) * UI_TIP_GAP);
	y0 = (uint16_t)(UI_TIP_Y + UI_INNER_PAD + (usableH - blockH) / 2U);
	return (uint16_t)(y0 + lineIndex * (CN_H + UI_TIP_GAP));
}

static void UI_FillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
	ST7789_FillRect(x, y, w, h, color);
}

static void UI_ClearArea(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t bg)
{
	ST7789_FillRect(x, y, w, h, bg);
}

static void UI_PaintBezel(void)
{
	UI_FillRect(0, 0, LCD_X_LENGTH, UI_SAFE_M, UI_BG);
	UI_FillRect(0, (uint16_t)(LCD_Y_LENGTH - UI_SAFE_M), LCD_X_LENGTH, UI_SAFE_M, UI_BG);
	UI_FillRect(0, 0, UI_SAFE_M, LCD_Y_LENGTH, UI_BG);
	UI_FillRect((uint16_t)(LCD_X_LENGTH - UI_SAFE_M), 0, UI_SAFE_M, LCD_Y_LENGTH, UI_BG);
	/* 四角再填一层，圆角屏对角线区域不可见 */
	UI_FillRect(UI_SAFE_M, UI_SAFE_M, UI_CORNER_PAD, UI_CORNER_PAD, UI_BG);
	UI_FillRect((uint16_t)(LCD_X_LENGTH - UI_SAFE_M - UI_CORNER_PAD), UI_SAFE_M,
		UI_CORNER_PAD, UI_CORNER_PAD, UI_BG);
	UI_FillRect(UI_SAFE_M, (uint16_t)(LCD_Y_LENGTH - UI_SAFE_M - UI_CORNER_PAD),
		UI_CORNER_PAD, UI_CORNER_PAD, UI_BG);
	UI_FillRect((uint16_t)(LCD_X_LENGTH - UI_SAFE_M - UI_CORNER_PAD),
		(uint16_t)(LCD_Y_LENGTH - UI_SAFE_M - UI_CORNER_PAD),
		UI_CORNER_PAD, UI_CORNER_PAD, UI_BG);
}

static void UI_DrawNumChar(uint16_t x, uint16_t y, char c)
{
	uint8_t fontLength;
	uint8_t *pfont;
	uint16_t textColor;
	uint16_t backColor;
	uint16_t rowBuf[24];
	uint16_t srcRow;
	uint16_t srcCol;
	uint16_t pix;
	uint8_t byteIndex;
	uint8_t bitIndex;
	uint16_t color;

	if (c < ' ' || c > '~')
		return;

	LCD_GetColors(&textColor, &backColor);
	fontLength = (uint8_t)((Font24x32.Width * Font24x32.Height) / 8);
	pfont = (uint8_t *)&Font24x32.table[(uint8_t)(c - ' ') * fontLength];

	ST7789_OpenWindow(x, y, UI_NUM_CHW, UI_NUM_CHH);
	ST7789_StartPixelWrite();

	for (srcRow = 0; srcRow < Font24x32.Height; srcRow++)
	{
		for (srcCol = 0; srcCol < Font24x32.Width; srcCol++)
		{
			pix = (uint16_t)(srcRow * Font24x32.Width + srcCol);
			byteIndex = (uint8_t)(pix / 8);
			bitIndex = (uint8_t)(pix % 8);
			if (pfont[byteIndex] & (0x80 >> bitIndex))
				color = textColor;
			else
				color = backColor;
			rowBuf[srcCol] = color;
		}
		ST7789_WritePixels(rowBuf, Font24x32.Width);
	}
	ST7789_EndWrite();
}

static void UI_DrawNumString(uint16_t x, uint16_t y, const char *str)
{
	while (str != NULL && *str != '\0')
	{
		UI_DrawNumChar(x, y, *str);
		x = (uint16_t)(x + UI_NUM_CHW);
		str++;
	}
}

static uint16_t UI_NumStringWidth(const char *str)
{
	uint16_t len = 0;

	while (str != NULL && str[len] != '\0')
		len++;
	return (uint16_t)(len * UI_NUM_CHW);
}

static void UI_DrawValueInline(uint16_t blockX, uint16_t blockW, uint16_t numY,
	uint16_t accent, const char *numStr, uint8_t unitIsPercent)
{
	uint16_t numW;
	uint16_t unitW;
	uint16_t totalW;
	uint16_t x;
	uint16_t unitY;
	uint16_t minX;
	uint16_t maxX;

	numW = UI_NumStringWidth(numStr);
	unitW = unitIsPercent ? 8U : CN_W;
	totalW = (uint16_t)(numW + UI_UNIT_GAP + unitW);
	x = UI_CenterX(blockX, blockW, totalW);
	minX = (uint16_t)(blockX + UI_INNER_PAD);
	maxX = (uint16_t)(blockX + blockW - UI_INNER_PAD - totalW);
	if (x < minX)
		x = minX;
	if (x > maxX)
		x = maxX;
	unitY = (uint16_t)(numY + UI_UNIT_DY);

	LCD_SetColors(accent, UI_CARD);
	UI_DrawNumString(x, numY, numStr);
	LCD_SetFont(&Font8x16);
	LCD_SetColors(UI_SUB, UI_CARD);
	if (unitIsPercent)
		ST7789_DispChar_EN((uint16_t)(x + numW + UI_UNIT_GAP), unitY, '%');
	else
		CN_DrawString((uint16_t)(x + numW + UI_UNIT_GAP), unitY, STR_UNIT_T);
}

static void UI_DrawAsciiLine(uint16_t x, uint16_t y, const char *str,
	uint16_t fg, uint16_t bg)
{
	uint16_t max_x;
	uint16_t char_w;

	if (str == NULL)
		return;

	LCD_SetFont(&Font8x16);
	char_w = Font8x16.Width;
	max_x = (uint16_t)(UI_BAR_X + UI_TEXT_MAX_W);
	LCD_SetColors(fg, bg);
	while (*str != '\0')
	{
		if ((uint16_t)(x + char_w) > max_x)
			break;
		ST7789_DispChar_EN(x, y, *str);
		x = (uint16_t)(x + char_w);
		str++;
	}
}

static void UI_DrawStatusBar(void)
{
	char line1[32];
	char line2[32];
	char line3[32];

	UI_FillRect(UI_X, UI_SAFE_M, UI_W, UI_TIME_BAR_H, UI_CARD_DARK);
	UI_FillRect(UI_X, (uint16_t)(UI_SAFE_M + UI_TIME_BAR_H - 1U), UI_W, 1, UI_BORDER);

	WiFiManager_GetStatusBar(line1, line2, line3, sizeof(line1));
	UI_DrawAsciiLine(UI_BAR_X, UI_BAR_Y1, line1,
		(strncmp(line1, "!RX", 3) == 0) ? UI_DANGER : UI_OK, UI_CARD_DARK);
	UI_DrawAsciiLine(UI_BAR_X, UI_BAR_Y2, line2,
		(strncmp(line2, "W OK", 4) == 0) ? UI_OK :
		(strncmp(line2, "W NG", 4) == 0 || strncmp(line2, "W TO", 4) == 0) ? UI_DANGER : UI_WARN, UI_CARD_DARK);
	UI_DrawAsciiLine(UI_BAR_X, UI_BAR_Y3, line3, WHITE, UI_CARD_DARK);
}

static void UI_DrawShell(void)
{
	UI_FillRect(UI_X, UI_Y, UI_W, UI_H, UI_CARD);
	UI_FillRect(UI_L_X, UI_Y, UI_HALF_W, 3, UI_TEMP);
	UI_FillRect(UI_R_X, UI_Y, UI_HALF_W, 3, UI_HUMI);
	UI_FillRect(UI_MID_X, (uint16_t)(UI_Y + 3), 1, (uint16_t)(UI_VAL_H - 3), UI_BORDER);
	UI_FillRect(UI_X, UI_TIP_Y, UI_W, 1, UI_BORDER);
	UI_FillRect(UI_X, (uint16_t)(UI_TIP_Y + 1), UI_W, (uint16_t)(UI_TIP_H - 1), UI_CARD_DARK);
	LCD_SetColors(UI_BORDER, UI_CARD);
	ST7789_DrawRectangle(UI_X, UI_Y, UI_W, UI_H, 0);

	LCD_SetColors(UI_SUB, UI_CARD);
	UI_DrawCnCentered(UI_L_X, UI_HALF_W, UI_LBL_Y, STR_TEMP);
	UI_DrawCnCentered(UI_R_X, UI_HALF_W, UI_LBL_Y, STR_HUMI);
}

static void UI_DrawFrame(void)
{
	char buf[8];

	UI_FillRect(0, 0, LCD_X_LENGTH, LCD_Y_LENGTH, UI_BG);
	UI_PaintBezel();
	UI_DrawStatusBar();
	UI_DrawShell();

	sprintf(buf, "--");
	UI_DrawValueInline(UI_L_X, UI_HALF_W, UI_NUM_Y, UI_TEMP, buf, 0);
	UI_DrawValueInline(UI_R_X, UI_HALF_W, UI_NUM_Y, UI_HUMI, buf, 1);
}

static void UI_DrawSafetyTip(uint8_t humi)
{
	LCD_SetFont(&Font8x16);
	UI_ClearArea((uint16_t)(UI_X + UI_INNER_PAD), (uint16_t)(UI_TIP_Y + UI_INNER_PAD),
		(uint16_t)(UI_W - 2U * UI_INNER_PAD), (uint16_t)(UI_TIP_H - 2U * UI_INNER_PAD), UI_CARD_DARK);

	if (humi >= HUMI_HIGH_DANGER)
	{
		LCD_SetColors(UI_DANGER, UI_CARD_DARK);
		UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(2, 0), STR_DANGER1);
		UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(2, 1), STR_DANGER3);
	}
	else if (humi >= HUMI_HIGH_WARN)
	{
		LCD_SetColors(UI_WARN, UI_CARD_DARK);
		UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(2, 0), STR_HUMI_HIGH1);
		UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(2, 1), STR_HUMI_HIGH2);
	}
	else if (humi <= HUMI_LOW_WARN)
	{
		LCD_SetColors(UI_WARN, UI_CARD_DARK);
		UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(2, 0), STR_HUMI_LOW1);
		UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(2, 1), STR_HUMI_LOW2);
	}
	else
	{
		LCD_SetColors(UI_OK, UI_CARD_DARK);
		UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(1, 0), STR_COMFORT);
	}
}

static void UI_DrawValues(uint8_t temp, uint8_t humi)
{
	char bufT[8];
	char bufH[8];

	sprintf(bufT, "%2d", temp);
	sprintf(bufH, "%2d", humi);

	UI_ClearArea((uint16_t)(UI_L_X + UI_INNER_PAD), (uint16_t)(UI_NUM_Y - 2),
		(uint16_t)(UI_HALF_W - 2U * UI_INNER_PAD), (uint16_t)(UI_NUM_ROW_H + 4), UI_CARD);
	UI_ClearArea((uint16_t)(UI_R_X + UI_INNER_PAD), (uint16_t)(UI_NUM_Y - 2),
		(uint16_t)(UI_HALF_W - 2U * UI_INNER_PAD), (uint16_t)(UI_NUM_ROW_H + 4), UI_CARD);
	UI_DrawValueInline(UI_L_X, UI_HALF_W, UI_NUM_Y, UI_TEMP, bufT, 0);
	UI_DrawValueInline(UI_R_X, UI_HALF_W, UI_NUM_Y, UI_HUMI, bufH, 1);
}

static void UI_ShowError(void)
{
	LCD_SetFont(&Font8x16);
	LCD_SetColors(UI_WARN, UI_CARD_DARK);
	UI_ClearArea((uint16_t)(UI_X + UI_INNER_PAD), (uint16_t)(UI_TIP_Y + UI_INNER_PAD),
		(uint16_t)(UI_W - 2U * UI_INNER_PAD), (uint16_t)(UI_TIP_H - 2U * UI_INNER_PAD), UI_CARD_DARK);
	UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(2, 0), STR_ERR1);
	UI_DrawCnCentered(UI_X, UI_W, UI_TipLineY(2, 1), STR_ERR2);
}

static uint8_t UI_TipLevel(uint8_t humi)
{
	if (humi >= HUMI_HIGH_DANGER)
		return 4;
	if (humi >= HUMI_HIGH_WARN)
		return 3;
	if (humi <= HUMI_LOW_WARN)
		return 2;
	return 1;
}

static void UI_UpdateValues(uint8_t temp, uint8_t humi)
{
	static uint8_t s_lastTemp = 0xFF;
	static uint8_t s_lastHumi = 0xFF;
	static uint8_t s_lastTip = 0xFF;
	uint8_t tip;

	if (temp != s_lastTemp || humi != s_lastHumi)
	{
		UI_DrawValues(temp, humi);
		s_lastTemp = temp;
		s_lastHumi = humi;
	}

	tip = UI_TipLevel(humi);
	if (tip != s_lastTip)
	{
		UI_DrawSafetyTip(humi);
		s_lastTip = tip;
	}
}

void TIM2_Config(void)
{	
	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStructure;
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);


	TIM_DeInit(TIM2);
	TIM_TimeBaseInitStructure.TIM_Prescaler = 7200; 	//72000000 / 7200 = 10000Hz
	TIM_TimeBaseInitStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInitStructure.TIM_Period = 10000; 		//10000 / 10000 = 1s
	TIM_TimeBaseInitStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInitStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM2, &TIM_TimeBaseInitStructure);
	TIM_Cmd(TIM2, ENABLE);


	TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);	
	NVIC_EnableIRQ(TIM2_IRQn);
	NVIC_SetPriority(TIM2_IRQn, 0);	


}

static void Boot_PrintResetReason(void)
{
	uint8_t any = 0;

	printf("Reset: ");
	if (RCC_GetFlagStatus(RCC_FLAG_LPWRRST) != RESET)
	{
		printf("LPWR ");
		any = 1;
	}
	if (RCC_GetFlagStatus(RCC_FLAG_WWDGRST) != RESET)
	{
		printf("WWDG ");
		any = 1;
	}
	if (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) != RESET)
	{
		printf("IWDG ");
		any = 1;
	}
	if (RCC_GetFlagStatus(RCC_FLAG_SFTRST) != RESET)
	{
		printf("SFT ");
		any = 1;
	}
	if (RCC_GetFlagStatus(RCC_FLAG_PORRST) != RESET)
	{
		printf("POR ");
		any = 1;
	}
	if (RCC_GetFlagStatus(RCC_FLAG_PINRST) != RESET)
	{
		printf("PIN ");
		any = 1;
	}
	if (any == 0U)
		printf("UNK ");
	printf("\r\n");
	RCC_ClearFlag();
}

static void Boot_PrintStartup(void)
{
	printf("\r\n");
	printf("========================================\r\n");
	printf("  STM32 BOOT  %s %s\r\n", __DATE__, __TIME__);
	Boot_PrintResetReason();
	printf("  App: DHT11 + WiFi + Beijing Time\r\n");
	printf("  WiFi SSID: %s\r\n", WIFI_SSID);
	printf("  Log UART: USART1 115200 (CH340)\r\n");
	printf("========================================\r\n");
}

int main(void)
{
	DHT11_Data_TypeDef dht;
	uint32_t dht_timer = 0;
	uint32_t ui_timer = 0;

	SysTick_Init();
	USART_Config();
	Boot_PrintStartup();

	ST7789_Init();
	ST7789_SetOrientation(6);
	LCD_SetFont(&Font8x16);

	LED_GPIO_Config();
	DHT11_Init();
	Buzzer_Init();
	TIM2_Config();
	WiFiManager_Init();
	printf("Peripherals init done, tick=%lu ms\r\n", (unsigned long)BSP_GetTickMs());
	printf("WiFi manager init done\r\n");

	UI_DrawFrame();
	Buzzer_PlayTwinkle();

	while (1)
	{
		WiFiManager_Process();
		WiFiTime_Tick();

		if ((BSP_GetTickMs() - ui_timer) >= 300U)
		{
			ui_timer = BSP_GetTickMs();
			UI_DrawStatusBar();
		}

		if ((BSP_GetTickMs() - dht_timer) >= 2000U)
		{
			dht_timer = BSP_GetTickMs();
			if (DHT11_Read_TempAndHumidity(&dht) == SUCCESS)
			{
				UI_UpdateValues(dht.temp_int, dht.humi_int);
				printf("T=%dC H=%d%%\r\n", dht.temp_int, dht.humi_int);
			}
			else
			{
				UI_ShowError();
				printf("DHT11 read error\r\n");
			}
		}

		Delay_ms(10);
	}
}
