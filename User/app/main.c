/**
 * @file    main.c
 * @brief   SmartEnvMonitor 智能环境监测站 — 应用入口
 *
 * @details 硬件平台: STM32F103VE + ST7789(240x320) + DHT11 + ESP8266
 *          软件架构: 低耦合模块化 BSP + LVGL UI + WiFi 天气服务
 *
 * 模块依赖:
 *   core/systick   — 毫秒延时
 *   usart          — 调试串口 USART1
 *   lcd/st7789     — SPI 显示屏
 *   lvgl_port      — LVGL 移植层
 *   ui             — 天气桌面界面
 *   dht11          — 室内温湿度
 *   wifi           — ESP8266 联网 / HTTP 对时 / Open-Meteo 天气
 *   led / buzzer   — 状态指示与开机提示音
 */
#include "stm32f10x.h"
#include "lvgl.h"
#include "./lcd/st7789/bsp_st7789.h"
#include "./lvgl_port/lv_port_disp.h"
#include "./lvgl_port/lv_port_tick.h"
#include "./ui/ui_desktop_tv.h"
#include "./usart/bsp_usart.h"
#include "./led/bsp_led.h"
#include "./core/systick/bsp_SysTick.h"
#include "./dht11/bsp_dht11.h"
#include "./buzzer/bsp_buzzer.h"
#include "./wifi/wifi_manager.h"
#include "./wifi/bsp_esp8266.h"
#include <stdio.h>

/** @brief 打印复位原因，便于排查异常重启 */
static void Boot_PrintResetReason(void)
{
	uint8_t any = 0U;

	printf("Reset: ");
	if (RCC_GetFlagStatus(RCC_FLAG_LPWRRST) != RESET) { printf("LPWR "); any = 1U; }
	if (RCC_GetFlagStatus(RCC_FLAG_WWDGRST) != RESET) { printf("WWDG "); any = 1U; }
	if (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) != RESET) { printf("IWDG "); any = 1U; }
	if (RCC_GetFlagStatus(RCC_FLAG_SFTRST) != RESET)  { printf("SFT ");  any = 1U; }
	if (RCC_GetFlagStatus(RCC_FLAG_PORRST) != RESET)  { printf("POR ");  any = 1U; }
	if (RCC_GetFlagStatus(RCC_FLAG_PINRST) != RESET)  { printf("PIN ");  any = 1U; }
	if (any == 0U)
		printf("UNK ");
	printf("\r\n");
	RCC_ClearFlag();
}

/** @brief 串口打印工程信息与 WiFi 配置 */
static void Boot_PrintStartup(void)
{
	printf("\r\n");
	printf("========================================\r\n");
	printf("  SmartEnvMonitor 智能环境监测站\r\n");
	printf("  Build: %s %s\r\n", __DATE__, __TIME__);
	Boot_PrintResetReason();
	printf("  MCU : STM32F103VE\r\n");
	printf("  LCD : ST7789 240x320 SPI\r\n");
	printf("  Sensor: DHT11 (indoor)\r\n");
	printf("  Network: ESP8266 WiFi\r\n");
	printf("  WiFi SSID: %s\r\n", WIFI_SSID);
	printf("  Log UART: USART1 @ 115200\r\n");
	printf("========================================\r\n");
}

/**
 * @brief TIM2 定时中断 — 驱动 RGB LED 心跳闪烁
 * @note  预分频 7200, 周期 10000 → 约 1s 翻转一次
 */
static void App_TIM2_Init(void)
{
	TIM_TimeBaseInitTypeDef tim;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
	TIM_DeInit(TIM2);
	tim.TIM_Prescaler = 7200U - 1U;
	tim.TIM_Period = 10000U - 1U;
	tim.TIM_ClockDivision = TIM_CKD_DIV1;
	tim.TIM_CounterMode = TIM_CounterMode_Up;
	tim.TIM_RepetitionCounter = 0U;
	TIM_TimeBaseInit(TIM2, &tim);
	TIM_Cmd(TIM2, ENABLE);
	TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);
	NVIC_EnableIRQ(TIM2_IRQn);
	NVIC_SetPriority(TIM2_IRQn, 0U);
}

/** @brief 初始化各 BSP 模块 (顺序: 时钟/串口 → 显示 → 传感器 → 网络) */
static void App_HardwareInit(void)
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
	App_TIM2_Init();
	WiFiManager_Init();

	printf("Hardware init done, tick=%lu ms\r\n", (unsigned long)BSP_GetTickMs());
}

int main(void)
{
	App_HardwareInit();

	printf("LVGL weather dashboard start\r\n");
	ui_desktop_tv_create();
	Buzzer_PlayTwinkle();

	/* 主循环: WiFi 状态机 + 本地时钟 + LVGL 刷新 + UI 业务 */
	while (1)
	{
		WiFiManager_Process();
		WiFiTime_Tick();
		lv_port_tick_handler();
		ui_desktop_tv_process();
		lv_timer_handler();
	}
}
