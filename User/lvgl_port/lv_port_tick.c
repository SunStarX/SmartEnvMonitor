#include "lvgl.h"
#include "./wifi/hal/bsp_esp8266.h"

static uint32_t s_tick_last;

void lv_port_tick_init(void)
{
	s_tick_last = BSP_GetTickMs();
}

void lv_port_tick_handler(void)
{
	uint32_t now;
	uint32_t elapsed;

	now = BSP_GetTickMs();
	elapsed = now - s_tick_last;
	if (elapsed > 0U)
	{
		lv_tick_inc(elapsed);
		s_tick_last = now;
	}
}
