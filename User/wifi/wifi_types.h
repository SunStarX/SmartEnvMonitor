#ifndef __WIFI_TYPES_H
#define __WIFI_TYPES_H

#include "stm32f10x.h"

/** WiFi 连接/同步状态 (应用层状态机) */
typedef enum
{
	WIFI_STATE_BOOT = 0,
	WIFI_STATE_CONNECTING,
	WIFI_STATE_SNTP_CFG,
	WIFI_STATE_SYNC_TIME,
	WIFI_STATE_READY,
	WIFI_STATE_FAILED
} WiFiState;

/** 北京时间 (对时服务输出) */
typedef struct
{
	uint16_t year;
	uint8_t month;
	uint8_t day;
	uint8_t hour;
	uint8_t minute;
	uint8_t second;
	uint8_t valid;
} BeijingTime;

/** 室外天气/AQI (天气服务输出) */
typedef struct
{
	int8_t temp;
	uint8_t humi;
	uint8_t code;
	int8_t temp_max;
	int8_t temp_min;
	int8_t apparent;
	uint8_t temp_range_valid;
	uint8_t apparent_valid;
	uint8_t wind_valid;
	uint16_t wind_x10;
	uint8_t sun_valid;
	uint8_t sun_rise_h;
	uint8_t sun_rise_m;
	uint8_t sun_set_h;
	uint8_t sun_set_m;
	uint16_t aqi;
	uint16_t pm25;
	uint8_t pm25_valid;
	uint8_t aqi_valid;
	uint8_t valid;
} WiFiWeatherInfo;

#endif
