#ifndef __WIFI_WEATHER_H
#define __WIFI_WEATHER_H

#include "./wifi/wifi_types.h"

void WiFiWeather_ModuleReset(void);
void WiFiWeather_ModuleClearAqi(void);
uint8_t WiFiWeather_IsPlausible(void);
void WiFiWeather_Parse(const char *response);
void WiFiAqi_Parse(const char *response);
uint8_t WiFiWeather_HttpResponseReady(const char *snap);
uint8_t WiFiAqi_HttpResponseReady(const char *snap);
void WiFiWeather_LogSummary(void);
WiFiWeatherInfo *WiFiWeather_ModuleMut(void);

#endif
