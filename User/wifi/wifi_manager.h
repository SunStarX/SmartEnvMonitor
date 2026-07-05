#ifndef __WIFI_MANAGER_H
#define __WIFI_MANAGER_H

#include "stm32f10x.h"

typedef enum
{
	WIFI_STATE_BOOT = 0,
	WIFI_STATE_CONNECTING,
	WIFI_STATE_SNTP_CFG,
	WIFI_STATE_SYNC_TIME,
	WIFI_STATE_READY,
	WIFI_STATE_FAILED
} WiFiState;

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

#define WIFI_SSID     "OYO3-1"  //"sunstar"
#define WIFI_PASSWORD "88888888"   //"@sunstar"

void WiFiManager_Init(void);
void WiFiManager_Process(void);
WiFiState WiFiManager_GetState(void);
const char *WiFiManager_GetStateText(void);
uint8_t WiFiTime_IsValid(void);
const BeijingTime *WiFiTime_Get(void);
void WiFiTime_GetDisplay(char *buf, uint16_t buf_size);
void WiFiTime_GetClock(char *buf, uint16_t buf_size);
void WiFiTime_Tick(void);
uint8_t WiFiWeather_IsValid(void);
const WiFiWeatherInfo *WiFiWeather_Get(void);
void WiFiManager_GetStatusBar(char *line1, char *line2, char *line3, uint16_t buf_size);

#endif /* __WIFI_MANAGER_H */
