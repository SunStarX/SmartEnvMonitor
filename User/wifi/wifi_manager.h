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

#define WIFI_SSID     "fufu88"  //"sunstar"
#define WIFI_PASSWORD "cwn256562."   //"@sunstar"

void WiFiManager_Init(void);
void WiFiManager_Process(void);
WiFiState WiFiManager_GetState(void);
const char *WiFiManager_GetStateText(void);
uint8_t WiFiTime_IsValid(void);
const BeijingTime *WiFiTime_Get(void);
void WiFiTime_GetDisplay(char *buf, uint16_t buf_size);
void WiFiTime_GetClock(char *buf, uint16_t buf_size);
void WiFiTime_Tick(void);
void WiFiManager_GetStatusBar(char *line1, char *line2, char *line3, uint16_t buf_size);

#endif /* __WIFI_MANAGER_H */
