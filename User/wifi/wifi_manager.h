#ifndef __WIFI_MANAGER_H
#define __WIFI_MANAGER_H

/**
 * WiFi 模块对外唯一入口 (应用层 / L4)
 * UI 与 main 只 include 本头文件，不直接依赖 hal/protocol/service
 */
#include "./wifi/wifi_types.h"

#define WIFI_SSID     "OYO3-1"
#define WIFI_PASSWORD "88888888"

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

#endif
