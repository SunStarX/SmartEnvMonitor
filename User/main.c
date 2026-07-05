/**
 * @brief  DHT11 + WiFi 对时 + LVGL 桌面小电视 UI
 * 显示屏: ST7789 SPI 240x320
 * 传感器: DHT11 @ PD2
 */

#include "stm32f10x.h"
#include "lvgl.h"
#include "./lcd/bsp_st7789.h"
#include "./lvgl_port/lv_port_disp.h"
#include "./lvgl_port/lv_port_tick.h"
#include "./ui/ui_desktop_tv.h"
#include "./usart/bsp_usart.h"
#include "./led/bsp_led.h"
#include "./SysTick/bsp_SysTick.h"
#include "./dht11/bsp_dht11.h"
#include "./buzzer/bsp_buzzer.h"
#include "./wifi/wifi_manager.h"
#include "./wifi/bsp_esp8266.h"
#include <stdio.h>

static void Boot_PrintResetReason(void)
{
	uint8_t any = 0;

	printf("Reset: ");
	if (RCC_GetFlagStatus(RCC_FLAG_LPWRRST) != RESET) { printf("LPWR "); any = 1; }
	if (RCC_GetFlagStatus(RCC_FLAG_WWDGRST) != RESET) { printf("WWDG "); any = 1; }
	if (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) != RESET) { printf("IWDG "); any = 1; }
	if (RCC_GetFlagStatus(RCC_FLAG_SFTRST) != RESET)  { printf("SFT ");  any = 1; }
	if (RCC_GetFlagStatus(RCC_FLAG_PORRST) != RESET)  { printf("POR ");  any = 1; }
	if (RCC_GetFlagStatus(RCC_FLAG_PINRST) != RESET)  { printf("PIN ");  any = 1; }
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
	printf("  App: LVGL Weather Dashboard + DHT11 + WiFi\r\n");
	printf("  WiFi SSID: %s\r\n", WIFI_SSID);
	printf("  Log UART: USART1 115200\r\n");
	printf("========================================\r\n");
}

void TIM2_Config(void)
{
	TIM_TimeBaseInitTypeDef tim;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
	TIM_DeInit(TIM2);
	tim.TIM_Prescaler = 7200 - 1;
	tim.TIM_Period = 10000 - 1;
	tim.TIM_ClockDivision = TIM_CKD_DIV1;
	tim.TIM_CounterMode = TIM_CounterMode_Up;
	tim.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM2, &tim);
	TIM_Cmd(TIM2, ENABLE);
	TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);
	NVIC_EnableIRQ(TIM2_IRQn);
	NVIC_SetPriority(TIM2_IRQn, 0);
}

int main(void)
{
	SysTick_Init();
	USART_Config();
	Boot_PrintStartup();

	ST7789_Init();
	ST7789_SetOrientation(6);

	lv_init();
	lv_port_disp_init();
	lv_port_tick_init();

	LED_GPIO_Config();
	DHT11_Init();
	Buzzer_Init();
	TIM2_Config();
	WiFiManager_Init();

	printf("Peripherals init done, tick=%lu ms\r\n", (unsigned long)BSP_GetTickMs());
	printf("LVGL Weather Dashboard start\r\n");

	ui_desktop_tv_create();
	Buzzer_PlayTwinkle();

	while (1)
	{
		WiFiManager_Process();
		WiFiTime_Tick();
		lv_port_tick_handler();
		ui_desktop_tv_process();
		lv_timer_handler();
	}
}
