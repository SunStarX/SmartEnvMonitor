/**

 * 深圳气象站 UI (LVGL)

 */

#include "lvgl.h"

#include "./ui/ui_desktop_tv.h"

#include "./ui/ui_weather_icons.h"

#include "./ui/ui_char_glyphs.h"

#include "./wifi/wifi_manager.h"

#include "./dht11/bsp_dht11.h"

#include "./wifi/hal/bsp_esp8266.h"

#include <stdio.h>

#include <string.h>



#define UI_BG           lv_color_hex(0x2A7FD4)

#define UI_HDR          lv_color_hex(0x1E6AAF)

#define UI_CARD         lv_color_hex(0x3589D8)

#define UI_WHITE        lv_color_hex(0xFFFFFF)

#define UI_DIM          lv_color_hex(0xB8D4F0)

#define UI_AQI_GOOD     lv_color_hex(0x81C784)

#define UI_AQI_MOD      lv_color_hex(0xFFF176)

#define UI_AQI_BAD      lv_color_hex(0xFF8A65)



#define UI_SCR_W        240

#define UI_SCR_H        320

#define UI_SAFE_TOP     4

#define UI_MARGIN       8

#define UI_HDR_H        44

#define UI_GAP          6

#define UI_CARD_BOTTOM  14

#define UI_CARD_H       (UI_SCR_H - UI_SAFE_TOP - UI_HDR_H - UI_GAP - UI_CARD_BOTTOM)

#define UI_ROW_H        26

#define UI_ROW_FIRST_Y  6

#define UI_LBL_X        8

#define UI_VAL_X        66

#define UI_ROW_IN_TEMP  6

#define UI_ROW_IN_HUMI  7

#define UI_DIV_Y        (UI_ROW_Y(UI_ROW_IN_TEMP) - 4)

#define UI_ROW_Y(i)     (UI_ROW_FIRST_Y + (lv_coord_t)(i) * UI_ROW_H)



typedef enum {

	WX_SUN = 0,

	WX_CLOUD,

	WX_RAIN,

	WX_STORM,

	WX_HOT

} ui_weather_kind_t;



static lv_obj_t *s_hdr;

static lv_obj_t *s_card;

static lv_obj_t *s_img_weather;

static lv_obj_t *s_img_city_shen;

static lv_obj_t *s_img_city_zhen;

static lv_obj_t *s_lbl_datetime;

static lv_obj_t *s_lbl_th;

static lv_obj_t *s_lbl_hilo;

static lv_obj_t *s_lbl_feel;

static lv_obj_t *s_lbl_air;

static lv_obj_t *s_lbl_wind;

static lv_obj_t *s_lbl_sun;

static lv_obj_t *s_img_aqi_grade;

static lv_obj_t *s_lbl_in_temp;

static lv_obj_t *s_lbl_in_humi;

static lv_obj_t *s_line_div;



static ui_weather_kind_t s_active_wx;

static uint32_t s_dht_timer;

static uint32_t s_ui_timer;

static uint8_t s_has_sensor;

static uint8_t s_last_temp;

static uint8_t s_last_humi;

static uint8_t s_last_sec;

static uint8_t s_last_wx_code;

static int8_t s_last_out_temp;

static uint8_t s_last_out_humi;

static uint16_t s_last_out_aqi;

static uint8_t s_last_out_aqi_valid;

static int8_t s_last_out_temp_max;

static int8_t s_last_out_temp_min;

static int8_t s_last_out_apparent;

static uint16_t s_last_out_wind_x10;

static uint16_t s_last_out_pm25;

static uint8_t s_last_out_temp_range_valid;

static uint8_t s_last_out_apparent_valid;

static uint8_t s_last_out_wind_valid;

static uint8_t s_last_out_pm25_valid;

static uint8_t s_last_out_sun_valid;

static uint8_t s_last_sun_rise_h;

static uint8_t s_last_sun_rise_m;

static uint8_t s_last_sun_set_h;

static uint8_t s_last_sun_set_m;

static uint8_t s_last_wx_valid;



static void ui_img_transparent(lv_obj_t *img);



static void ui_set_montserrat(lv_obj_t *label, const lv_font_t *font)

{

	lv_obj_set_style_text_font(label, font, 0);

}



static void ui_glyph_pair(lv_obj_t *parent, lv_obj_t **a, lv_obj_t **b,

	const lv_img_dsc_t *ga, const lv_img_dsc_t *gb, lv_coord_t x, lv_coord_t y)

{

	*a = lv_img_create(parent);

	lv_img_set_src(*a, ga);

	ui_img_transparent(*a);

	lv_obj_align(*a, LV_ALIGN_TOP_LEFT, x, y);



	*b = lv_img_create(parent);

	lv_img_set_src(*b, gb);

	ui_img_transparent(*b);

	lv_obj_align_to(*b, *a, LV_ALIGN_OUT_RIGHT_MID, 0, 0);

}



static void ui_row_label2(lv_obj_t *parent, const lv_img_dsc_t *ga,

	const lv_img_dsc_t *gb, lv_coord_t y)

{

	lv_obj_t *a;

	lv_obj_t *b;



	ui_glyph_pair(parent, &a, &b, ga, gb, UI_LBL_X, y);

}



static void ui_row_label3(lv_obj_t *parent, const lv_img_dsc_t *ga,

	const lv_img_dsc_t *gb, const lv_img_dsc_t *gc, lv_coord_t y)

{

	lv_obj_t *a;

	lv_obj_t *b;

	lv_obj_t *c;



	ui_glyph_pair(parent, &a, &b, ga, gb, UI_LBL_X, y);

	c = lv_img_create(parent);

	lv_img_set_src(c, gc);

	ui_img_transparent(c);

	lv_obj_align_to(c, b, LV_ALIGN_OUT_RIGHT_MID, 0, 0);

}



static lv_obj_t *ui_row_value(lv_obj_t *parent, lv_coord_t y)

{

	lv_obj_t *lbl;



	lbl = lv_label_create(parent);

	lv_label_set_text(lbl, "--");

	lv_obj_set_style_text_color(lbl, UI_WHITE, 0);

	ui_set_montserrat(lbl, &lv_font_montserrat_16);

	lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, UI_VAL_X, y + 1);

	return lbl;

}



static lv_color_t ui_aqi_color(uint16_t aqi)

{

	if (aqi <= 50U)

		return UI_AQI_GOOD;

	if (aqi <= 100U)

		return UI_AQI_MOD;

	return UI_AQI_BAD;

}



static uint8_t ui_wx_field_changed(const WiFiWeatherInfo *wx)

{

	if (!s_last_wx_valid)

		return 1U;

	if (wx->code != s_last_wx_code || wx->temp != s_last_out_temp

		|| wx->humi != s_last_out_humi || wx->aqi_valid != s_last_out_aqi_valid

		|| (wx->aqi_valid && wx->aqi != s_last_out_aqi)

		|| wx->pm25_valid != s_last_out_pm25_valid

		|| (wx->pm25_valid && wx->pm25 != s_last_out_pm25)

		|| wx->temp_range_valid != s_last_out_temp_range_valid

		|| wx->apparent_valid != s_last_out_apparent_valid

		|| wx->wind_valid != s_last_out_wind_valid

		|| wx->sun_valid != s_last_out_sun_valid)

		return 1U;

	if (wx->temp_range_valid

		&& (wx->temp_max != s_last_out_temp_max || wx->temp_min != s_last_out_temp_min))

		return 1U;

	if (wx->apparent_valid && wx->apparent != s_last_out_apparent)

		return 1U;

	if (wx->wind_valid && wx->wind_x10 != s_last_out_wind_x10)

		return 1U;

	if (wx->sun_valid

		&& (wx->sun_rise_h != s_last_sun_rise_h || wx->sun_rise_m != s_last_sun_rise_m

			|| wx->sun_set_h != s_last_sun_set_h || wx->sun_set_m != s_last_sun_set_m))

		return 1U;

	return 0U;

}



static void ui_wx_remember(const WiFiWeatherInfo *wx)

{

	s_last_wx_valid = 1;

	s_last_wx_code = wx->code;

	s_last_out_temp = wx->temp;

	s_last_out_humi = wx->humi;

	s_last_out_aqi_valid = wx->aqi_valid;

	s_last_out_aqi = wx->aqi_valid ? wx->aqi : 0U;

	s_last_out_pm25_valid = wx->pm25_valid;

	s_last_out_pm25 = wx->pm25_valid ? wx->pm25 : 0U;

	s_last_out_temp_range_valid = wx->temp_range_valid;

	s_last_out_temp_max = wx->temp_max;

	s_last_out_temp_min = wx->temp_min;

	s_last_out_apparent_valid = wx->apparent_valid;

	s_last_out_apparent = wx->apparent;

	s_last_out_wind_valid = wx->wind_valid;

	s_last_out_wind_x10 = wx->wind_x10;

	s_last_out_sun_valid = wx->sun_valid;

	s_last_sun_rise_h = wx->sun_rise_h;

	s_last_sun_rise_m = wx->sun_rise_m;

	s_last_sun_set_h = wx->sun_set_h;

	s_last_sun_set_m = wx->sun_set_m;

}



static void ui_aqi_grade_show(uint16_t aqi, uint8_t valid)

{

	if (s_img_aqi_grade == NULL)

		return;

	if (!valid || aqi > 100U)

	{

		lv_obj_add_flag(s_img_aqi_grade, LV_OBJ_FLAG_HIDDEN);

		return;

	}

	lv_obj_clear_flag(s_img_aqi_grade, LV_OBJ_FLAG_HIDDEN);

	lv_img_set_src(s_img_aqi_grade, (aqi <= 50U) ? &ui_gly_you : &ui_gly_liang);

}



static void ui_no_scroll(lv_obj_t *obj)

{

	lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);

}



static void ui_flat(lv_obj_t *obj, lv_color_t bg, lv_coord_t radius)

{

	lv_obj_set_style_bg_color(obj, bg, 0);

	lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);

	lv_obj_set_style_border_width(obj, 0, 0);

	lv_obj_set_style_radius(obj, radius, 0);

	lv_obj_set_style_pad_all(obj, 0, 0);

	lv_obj_set_style_shadow_width(obj, 0, 0);

	ui_no_scroll(obj);

}



static void ui_img_transparent(lv_obj_t *img)

{

	lv_obj_set_style_bg_opa(img, LV_OPA_TRANSP, 0);

	lv_obj_set_style_border_width(img, 0, 0);

	lv_obj_set_style_pad_all(img, 0, 0);

}



static ui_weather_kind_t ui_weather_kind_from_code(uint8_t code)

{

	if (code == 0U)

		return WX_SUN;

	if (code <= 3U)

		return WX_CLOUD;

	if (code >= 95U)

		return WX_STORM;

	if (code >= 51U)

		return WX_RAIN;

	if (code >= 30U && code <= 35U)

		return WX_HOT;

	return WX_CLOUD;

}



static const lv_img_dsc_t *ui_weather_img_src(ui_weather_kind_t kind)

{

	switch (kind) {

	case WX_CLOUD: return &ui_icon_cloud;

	case WX_RAIN:  return &ui_icon_rain;

	case WX_STORM: return &ui_icon_storm;

	case WX_HOT:   return &ui_icon_hot;

	default:       return &ui_icon_sun;

	}

}



static void ui_weather_icon_show(ui_weather_kind_t kind)

{

	if (s_img_weather == NULL || kind == s_active_wx)

		return;

	s_active_wx = kind;

	lv_img_set_src(s_img_weather, ui_weather_img_src(kind));

}



void ui_desktop_tv_create(void)

{

	lv_obj_t *scr;

	lv_coord_t card_y;



	scr = lv_scr_act();

	ui_flat(scr, UI_BG, 0);



	s_hdr = lv_obj_create(scr);

	lv_obj_set_size(s_hdr, UI_SCR_W, UI_HDR_H);

	lv_obj_align(s_hdr, LV_ALIGN_TOP_MID, 0, UI_SAFE_TOP);

	ui_flat(s_hdr, UI_HDR, 0);



	ui_glyph_pair(s_hdr, &s_img_city_shen, &s_img_city_zhen,

		&ui_gly_shen, &ui_gly_zhen, UI_MARGIN, 8);



	s_lbl_datetime = lv_label_create(s_hdr);

	lv_label_set_text(s_lbl_datetime, "----/--/-- --:--:--");

	lv_obj_set_style_text_color(s_lbl_datetime, UI_DIM, 0);

	ui_set_montserrat(s_lbl_datetime, &lv_font_montserrat_14);

	lv_obj_align(s_lbl_datetime, LV_ALIGN_TOP_RIGHT, -UI_MARGIN, 22);



	card_y = UI_SAFE_TOP + UI_HDR_H + UI_GAP;

	s_card = lv_obj_create(scr);

	lv_obj_set_size(s_card, UI_SCR_W - UI_MARGIN * 2, UI_CARD_H);

	lv_obj_align(s_card, LV_ALIGN_TOP_MID, 0, card_y);

	ui_flat(s_card, UI_CARD, 10);



	ui_row_label3(s_card, &ui_gly_wen, &ui_gly_shi_wet, &ui_gly_du, UI_ROW_Y(0));

	s_lbl_th = ui_row_value(s_card, UI_ROW_Y(0));



	ui_row_label3(s_card, &ui_gly_gao, &ui_gly_di, &ui_gly_wen, UI_ROW_Y(1));

	s_lbl_hilo = ui_row_value(s_card, UI_ROW_Y(1));



	ui_row_label2(s_card, &ui_gly_ti, &ui_gly_gan, UI_ROW_Y(2));

	s_lbl_feel = ui_row_value(s_card, UI_ROW_Y(2));



	ui_row_label2(s_card, &ui_gly_kong, &ui_gly_qi, UI_ROW_Y(3));

	s_lbl_air = ui_row_value(s_card, UI_ROW_Y(3));



	s_img_aqi_grade = lv_img_create(s_card);

	lv_img_set_src(s_img_aqi_grade, &ui_gly_you);

	ui_img_transparent(s_img_aqi_grade);

	lv_obj_align_to(s_img_aqi_grade, s_lbl_air, LV_ALIGN_OUT_RIGHT_MID, 4, 0);

	lv_obj_add_flag(s_img_aqi_grade, LV_OBJ_FLAG_HIDDEN);



	ui_row_label2(s_card, &ui_gly_feng, &ui_gly_su, UI_ROW_Y(4));

	s_lbl_wind = ui_row_value(s_card, UI_ROW_Y(4));



	ui_row_label2(s_card, &ui_gly_ri, &ui_gly_chu, UI_ROW_Y(5));

	s_lbl_sun = ui_row_value(s_card, UI_ROW_Y(5));



	s_img_weather = lv_img_create(s_card);

	lv_img_set_src(s_img_weather, &ui_icon_sun);

	lv_img_set_zoom(s_img_weather, 160);

	ui_img_transparent(s_img_weather);

	lv_obj_align(s_img_weather, LV_ALIGN_TOP_RIGHT, -UI_MARGIN, 8);



	s_line_div = lv_obj_create(s_card);

	lv_obj_set_size(s_line_div, UI_SCR_W - UI_MARGIN * 2 - 16, 1);

	lv_obj_align(s_line_div, LV_ALIGN_TOP_LEFT, UI_MARGIN, UI_DIV_Y);

	ui_flat(s_line_div, UI_DIM, 0);

	lv_obj_set_style_bg_opa(s_line_div, LV_OPA_40, 0);



	ui_row_label2(s_card, &ui_gly_wen, &ui_gly_du, UI_ROW_Y(UI_ROW_IN_TEMP));

	s_lbl_in_temp = ui_row_value(s_card, UI_ROW_Y(UI_ROW_IN_TEMP));



	ui_row_label2(s_card, &ui_gly_shi_wet, &ui_gly_du, UI_ROW_Y(UI_ROW_IN_HUMI));

	s_lbl_in_humi = ui_row_value(s_card, UI_ROW_Y(UI_ROW_IN_HUMI));



	s_active_wx = WX_SUN;

	s_dht_timer = 0;

	s_ui_timer = 0;

	s_has_sensor = 0;

	s_last_temp = 0xFF;

	s_last_humi = 0xFF;

	s_last_sec = 0xFF;

	s_last_wx_code = 0xFF;

	s_last_out_temp = (int8_t)0x7F;

	s_last_out_humi = 0xFF;

	s_last_out_aqi = 0xFFFFU;

	s_last_out_aqi_valid = 0U;

	s_last_out_pm25_valid = 0U;

	s_last_out_temp_range_valid = 0U;

	s_last_out_apparent_valid = 0U;

	s_last_out_wind_valid = 0U;

	s_last_out_sun_valid = 0U;

	s_last_wx_valid = 0;

}



static void ui_update_time(void)

{

	char buf[32];

	const BeijingTime *t;



	if (WiFiTime_IsValid()) {

		t = WiFiTime_Get();

		snprintf(buf, sizeof(buf), "%04u/%02u/%02u %02u:%02u:%02u",

			(unsigned)t->year, (unsigned)t->month, (unsigned)t->day,

			(unsigned)t->hour, (unsigned)t->minute, (unsigned)t->second);

		lv_label_set_text(s_lbl_datetime, buf);

		s_last_sec = t->second;

	} else {

		lv_label_set_text(s_lbl_datetime, "----/--/-- --:--:--");

	}

}



static void ui_update_outdoor(void)

{

	char buf[32];

	const WiFiWeatherInfo *wx;

	ui_weather_kind_t kind;

	uint8_t valid;



	valid = WiFiWeather_IsValid();

	if (!valid)

	{

		s_last_wx_valid = 0;

		lv_label_set_text(s_lbl_th, "--");

		lv_label_set_text(s_lbl_hilo, "--");

		lv_label_set_text(s_lbl_feel, "--");

		lv_label_set_text(s_lbl_air, "--");

		lv_obj_set_style_text_color(s_lbl_air, UI_WHITE, 0);

		lv_label_set_text(s_lbl_wind, "--");

		lv_label_set_text(s_lbl_sun, "--");

		ui_aqi_grade_show(0, 0);

		return;

	}



	wx = WiFiWeather_Get();

	if (!ui_wx_field_changed(wx))

		return;



	ui_wx_remember(wx);



	snprintf(buf, sizeof(buf), "%d\xc2\xb0""C  %u%%",

		(int)wx->temp, (unsigned)wx->humi);

	lv_label_set_text(s_lbl_th, buf);



	if (wx->temp_range_valid)

		snprintf(buf, sizeof(buf), "%d~%d\xc2\xb0""C",

			(int)wx->temp_max, (int)wx->temp_min);

	else

		strcpy(buf, "--");

	lv_label_set_text(s_lbl_hilo, buf);



	if (wx->apparent_valid)

		snprintf(buf, sizeof(buf), "%d\xc2\xb0""C", (int)wx->apparent);

	else

		strcpy(buf, "--");

	lv_label_set_text(s_lbl_feel, buf);



	if (wx->aqi_valid && wx->pm25_valid)

		snprintf(buf, sizeof(buf), "%u  PM%u",

			(unsigned)wx->aqi, (unsigned)wx->pm25);

	else if (wx->aqi_valid)

		snprintf(buf, sizeof(buf), "%u", (unsigned)wx->aqi);

	else

		strcpy(buf, "--");

	lv_label_set_text(s_lbl_air, buf);

	if (wx->aqi_valid)

		lv_obj_set_style_text_color(s_lbl_air, ui_aqi_color(wx->aqi), 0);

	else

		lv_obj_set_style_text_color(s_lbl_air, UI_WHITE, 0);

	ui_aqi_grade_show(wx->aqi_valid ? wx->aqi : 0U, wx->aqi_valid);

	lv_obj_align_to(s_img_aqi_grade, s_lbl_air, LV_ALIGN_OUT_RIGHT_MID, 4, 0);



	if (wx->wind_valid)

		snprintf(buf, sizeof(buf), "%u.%u m/s",

			(unsigned)(wx->wind_x10 / 10U),

			(unsigned)(wx->wind_x10 % 10U));

	else

		strcpy(buf, "--");

	lv_label_set_text(s_lbl_wind, buf);



	if (wx->sun_valid)

		snprintf(buf, sizeof(buf), "%02u:%02u-%02u:%02u",

			(unsigned)wx->sun_rise_h, (unsigned)wx->sun_rise_m,

			(unsigned)wx->sun_set_h, (unsigned)wx->sun_set_m);

	else

		strcpy(buf, "--");

	lv_label_set_text(s_lbl_sun, buf);



	kind = ui_weather_kind_from_code(wx->code);

	ui_weather_icon_show(kind);

}



static void ui_update_indoor(uint8_t temp, uint8_t humi, uint8_t ok)

{

	char buf[16];



	if (!ok) {

		lv_label_set_text(s_lbl_in_temp, "--");

		lv_label_set_text(s_lbl_in_humi, "--");

		return;

	}



	snprintf(buf, sizeof(buf), "%u\xc2\xb0""C", (unsigned)temp);

	lv_label_set_text(s_lbl_in_temp, buf);



	snprintf(buf, sizeof(buf), "%u%%", (unsigned)humi);

	lv_label_set_text(s_lbl_in_humi, buf);

}



void ui_desktop_tv_process(void)

{

	uint32_t now;

	DHT11_Data_TypeDef dht;

	const BeijingTime *t;



	now = BSP_GetTickMs();

	ui_update_outdoor();



	if (WiFiTime_IsValid()) {

		t = WiFiTime_Get();

		if (t->second != s_last_sec || (now - s_ui_timer) >= 500U) {

			s_ui_timer = now;

			ui_update_time();

		}

	} else if ((now - s_ui_timer) >= 500U) {

		s_ui_timer = now;

		ui_update_time();

	}



	if ((now - s_dht_timer) >= 2000U) {

		s_dht_timer = now;

		if (DHT11_Read_TempAndHumidity(&dht) == SUCCESS) {

			if (dht.temp_int != s_last_temp || dht.humi_int != s_last_humi || !s_has_sensor) {

				ui_update_indoor(dht.temp_int, dht.humi_int, 1);

				s_last_temp = dht.temp_int;

				s_last_humi = dht.humi_int;

				s_has_sensor = 1;

				printf("Indoor T=%dC H=%d%%\r\n", dht.temp_int, dht.humi_int);

			}

		} else {

			ui_update_indoor(0, 0, 0);

			printf("DHT11 read error\r\n");

		}

	}

}


