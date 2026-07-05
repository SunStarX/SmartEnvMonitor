#ifndef __WIFI_HTTP_H
#define __WIFI_HTTP_H

#include "stdint.h"

#define WIFI_HTTP_PAYLOAD_BUF 1536U

typedef enum
{
	WIFI_HTTP_JOB_TIME = 0,
	WIFI_HTTP_JOB_WEATHER,
	WIFI_HTTP_JOB_AQI
} WifiHttpJob;

typedef void (*WifiHttpFinishFn)(uint8_t ok, WifiHttpJob job, const char *log_snap);

void WifiHttp_Init(WifiHttpFinishFn on_finish);
void WifiHttp_Process(void);
uint8_t WifiHttp_IsBusy(void);
WifiHttpJob WifiHttp_GetJob(void);
uint8_t WifiHttp_GetSiteIndex(void);

void WifiHttp_StartTime(void);
void WifiHttp_StartWeather(void);
void WifiHttp_StartAqiChain(void);

void WifiHttp_KeepResponse(const char *snap);
const char *WifiHttp_GetSavedResponse(void);
uint16_t WifiHttp_CopyPayload(const char *snap, char *out, uint16_t out_sz);
void WifiHttp_LogRaw(const char *tag, const char *snap);

#endif
