#ifndef __WIFI_TIME_H
#define __WIFI_TIME_H

#include "./wifi/wifi_types.h"

/* 对时模块内部接口 (wifi_http / wifi_manager 使用) */
void WiFiTime_ModuleReset(void);
void WiFiTime_ModuleInvalidate(void);
uint8_t WiFiTime_IsPlausible(void);
uint8_t WiFiTime_HttpResponseReady(const char *snap);
void WiFiTime_TryParseHttp(const char *response);
void WiFiTime_PrintSynced(const char *via);

#endif
