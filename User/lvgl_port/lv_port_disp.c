/**
 * LVGL 显示移植 — ST7789 SPI RGB565
 * partial buffer + 区域裁剪 flush
 */
#include "lvgl.h"
#include "./lcd/st7789/bsp_st7789.h"

#define LVGL_HOR_RES   ST7789_WIDTH
#define LVGL_VER_RES   ST7789_HEIGHT
#define LVGL_BUF_LINES 30U

static lv_disp_draw_buf_t s_draw_buf;
static lv_color_t s_buf1[LVGL_HOR_RES * LVGL_BUF_LINES];
static lv_disp_drv_t s_disp_drv;

static void disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
	int32_t x1;
	int32_t y1;
	int32_t x2;
	int32_t y2;
	int32_t w;
	int32_t h;
	int32_t area_w;

	if (area->x2 < 0 || area->y2 < 0 || area->x1 > (LVGL_HOR_RES - 1) ||
		area->y1 > (LVGL_VER_RES - 1))
	{
		lv_disp_flush_ready(drv);
		return;
	}

	x1 = area->x1 < 0 ? 0 : area->x1;
	y1 = area->y1 < 0 ? 0 : area->y1;
	x2 = area->x2 > (LVGL_HOR_RES - 1) ? (LVGL_HOR_RES - 1) : area->x2;
	y2 = area->y2 > (LVGL_VER_RES - 1) ? (LVGL_VER_RES - 1) : area->y2;

	w = x2 - x1 + 1;
	h = y2 - y1 + 1;
	area_w = area->x2 - area->x1 + 1;
	color_p += (y1 - area->y1) * area_w + (x1 - area->x1);

	ST7789_OpenWindow((uint16_t)x1, (uint16_t)y1, (uint16_t)w, (uint16_t)h);
	ST7789_StartPixelWrite();
	ST7789_WritePixels((const uint16_t *)color_p, (uint32_t)w * (uint32_t)h);
	ST7789_EndWrite();

	lv_disp_flush_ready(drv);
}

void lv_port_disp_init(void)
{
	lv_disp_draw_buf_init(&s_draw_buf, s_buf1, NULL, LVGL_HOR_RES * LVGL_BUF_LINES);

	lv_disp_drv_init(&s_disp_drv);
	s_disp_drv.hor_res = LVGL_HOR_RES;
	s_disp_drv.ver_res = LVGL_VER_RES;
	s_disp_drv.flush_cb = disp_flush;
	s_disp_drv.draw_buf = &s_draw_buf;
	s_disp_drv.color_chroma_key = lv_color_hex(0xFF00FF);
	lv_disp_drv_register(&s_disp_drv);
}
