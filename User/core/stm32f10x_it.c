/**
 * @file    stm32f10x_it.c
 * @brief   中断服务函数 — Cortex 内核异常 + 外设 IRQ
 * @note    SmartEnvMonitor 工程: SysTick 供延时; TIM2 驱动 RGB LED 交替闪烁
 */
#include "stm32f10x_it.h"
#include "./core/systick/bsp_SysTick.h"
#include "./led/bsp_led.h"
#include <stdbool.h>

/* ---------- Cortex-M3 内核异常 ---------- */

void NMI_Handler(void)
{
}

void HardFault_Handler(void)
{
	while (1) { }
}

void MemManage_Handler(void)
{
	while (1) { }
}

void BusFault_Handler(void)
{
	while (1) { }
}

void UsageFault_Handler(void)
{
	while (1) { }
}

void SVC_Handler(void)
{
}

void DebugMon_Handler(void)
{
}

void PendSV_Handler(void)
{
}

/** SysTick 1ms — 递减 bsp_SysTick 中的 TimingDelay 计数 */
void SysTick_Handler(void)
{
	TimingDelay_Decrement();
}

/* ---------- 外设中断 ---------- */

/**
 * @brief TIM2 更新中断 — 红/绿 LED 交替指示系统运行
 */
void TIM2_IRQHandler(void)
{
	static bool s_led_toggle;

	TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
	if (s_led_toggle)
	{
		LED_GREEN;
		s_led_toggle = false;
	}
	else
	{
		LED_RED;
		s_led_toggle = true;
	}
}
