#include "./wifi/wifi_manager.h"
#include "./wifi/hal/at_engine.h"
#include "./wifi/hal/bsp_esp8266.h"
#include "./wifi/protocol/wifi_http.h"
#include "./wifi/service/wifi_time.h"
#include "./wifi/service/wifi_weather.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static WiFiState s_wifi_state = WIFI_STATE_BOOT;
static uint32_t s_next_resync_ms;
static uint32_t s_weather_next_ms;
static uint8_t s_weather_pending;
static uint32_t s_boot_ready_ms;
static char s_status_text[32];
static uint8_t s_esp_alive;
static uint8_t s_wifi_online;

static char s_cwjap_cmd[64];

static AtCmdStep s_connect_steps[] =
{
	{ "AT",                 NULL,            NULL,           3000U, 3U },
	{ "ATE0",               "OK",            NULL,           3000U, 3U },
	{ "AT+GMR",             "SDK version",   "Bin version",  3000U, 1U },
	{ "AT+CWMODE=1",        "OK",            NULL,           5000U, 3U },
	{ "AT+CWQAP",           "OK",            "WIFI DISCONNECT", 5000U, 2U },
	{ s_cwjap_cmd,          "WIFI GOT IP",   "OK",           60000U, 1U }
};

static const char *WiFi_AbbrevCmd(const char *cmd)
{
	if (cmd == NULL || cmd[0] == '\0')
		return "--";
	if (strncmp(cmd, "AT+CWJAP", 8) == 0)
		return "JAP";
	if (strncmp(cmd, "AT+CWMODE", 9) == 0)
		return "MODE";
	if (strncmp(cmd, "AT+CIPSNTPCFG", 13) == 0)
		return "SNTP";
	if (strncmp(cmd, "AT+CIPSNTPTIME", 14) == 0)
		return "NTP?";
	if (strcmp(cmd, "AT") == 0)
		return "AT";
	if (strcmp(cmd, "ATE0") == 0)
		return "E0";
	return "CMD";
}

static void WiFiManager_UpdateAliveFlag(void)
{
	if (ESP8266_GetRxTotal() > 0U)
		s_esp_alive = 1;
	if (ESP8266_RxContains("OK") || ESP8266_RxContains("ready"))
		s_esp_alive = 1;
}

static void WifiManager_SetHttpStatus(WifiHttpJob job)
{
	switch (job)
	{
	case WIFI_HTTP_JOB_WEATHER:
		strcpy(s_status_text, "HttpWx");
		break;
	case WIFI_HTTP_JOB_AQI:
		strcpy(s_status_text, "HttpAqi");
		break;
	default:
		strcpy(s_status_text, "HttpTime");
		break;
	}
}

static void WifiManager_OnHttpFinish(uint8_t ok, WifiHttpJob job, const char *log_snap)
{
	const char *tag;
	uint32_t now;
	const WiFiWeatherInfo *wx;
	WiFiWeatherInfo *wx_mut;
	char payload[WIFI_HTTP_PAYLOAD_BUF];
	uint16_t json_len;
	uint8_t ready;

	now = BSP_GetTickMs();

	if (job == WIFI_HTTP_JOB_WEATHER || job == WIFI_HTTP_JOB_AQI)
	{
		if (job == WIFI_HTTP_JOB_AQI)
			WifiHttp_LogRaw("aqi", log_snap);
		else
			WifiHttp_LogRaw("weather", log_snap);

		wx = WiFiWeather_Get();
		wx_mut = WiFiWeather_ModuleMut();

		if (ok && WiFiWeather_IsPlausible())
		{
			WiFiWeather_LogSummary();
			if (!wx->aqi_valid && job == WIFI_HTTP_JOB_AQI)
				printf("AQI fetch failed (weather kept)\r\n");
			strcpy(s_status_text, "WxOK");
		}
		else if (WiFiWeather_IsPlausible())
		{
			printf("Weather Shiyan: %dC %u%% (partial, AQI missing)\r\n",
				(int)wx->temp, (unsigned)wx->humi);
			wx_mut->aqi_valid = 0U;
			wx_mut->pm25_valid = 0U;
			strcpy(s_status_text, "WxOK");
		}
		else
		{
			if (job == WIFI_HTTP_JOB_WEATHER)
			{
				if (!wx->valid)
					WiFiWeather_Parse(log_snap);
				json_len = WifiHttp_CopyPayload(log_snap, payload, sizeof(payload));
				ready = WiFiWeather_HttpResponseReady(log_snap);
				printf("Weather fetch failed json=%u ready=%u\r\n",
					(unsigned)json_len, (unsigned)ready);
			}
			else if (job == WIFI_HTTP_JOB_AQI)
			{
				if (!wx->aqi_valid)
					WiFiAqi_Parse(log_snap);
				json_len = WifiHttp_CopyPayload(log_snap, payload, sizeof(payload));
				ready = WiFiAqi_HttpResponseReady(log_snap);
				printf("AQI fetch failed json=%u ready=%u\r\n",
					(unsigned)json_len, (unsigned)ready);
			}
			else
				printf("Weather fetch failed\r\n");

			if (!WiFiWeather_IsPlausible())
				wx_mut->valid = 0U;
			wx_mut->aqi_valid = 0U;
			wx_mut->pm25_valid = 0U;
			strcpy(s_status_text, "WxFail");
		}
		s_weather_next_ms = now + 1800000U;
		s_wifi_state = WIFI_STATE_READY;
		return;
	}

	tag = "time";
	WifiHttp_LogRaw(tag, log_snap);

	if (ok && WiFiTime_IsValid() && WiFiTime_IsPlausible())
	{
		WiFiTime_PrintSynced("HTTP");
		strcpy(s_status_text, "TimeOK");
	}
	else if (ok && WiFiTime_IsValid())
	{
		WiFiTime_ModuleInvalidate();
		printf("HTTP time rejected (invalid parse)\r\n");
		strcpy(s_status_text, "TimeFail");
	}
	else
	{
		printf("HTTP time failed\r\n");
		strcpy(s_status_text, "TimeFail");
	}

	s_wifi_state = WIFI_STATE_READY;
	s_next_resync_ms = now + 60000U;
	if (ok && WiFiTime_IsPlausible())
		s_weather_pending = 1U;
}

static void WiFiManager_OnConnectDone(AtEngineResult result)
{
	if (result == AT_ENGINE_OK)
	{
		s_wifi_online = 1;
		strcpy(s_status_text, "WiFiOK");
		printf("WiFi connected: %s\r\n", WIFI_SSID);
		printf("Use HTTP for time (no SNTP on this module)\r\n");
		s_wifi_state = WIFI_STATE_SYNC_TIME;
		WifiManager_SetHttpStatus(WIFI_HTTP_JOB_TIME);
		WifiHttp_StartTime();
	}
	else
	{
		s_wifi_state = WIFI_STATE_FAILED;
		s_wifi_online = 0;
		strcpy(s_status_text, "WiFiFail");
		printf("WiFi connect failed (%d)\r\n", result);
		printf("RX: %.160s\r\n", AT_Engine_GetResponse());
		s_next_resync_ms = BSP_GetTickMs() + 15000U;
	}
}

void WiFiManager_Init(void)
{
	WiFiTime_ModuleReset();
	WiFiWeather_ModuleReset();
	strcpy(s_status_text, "Init");
	s_wifi_state = WIFI_STATE_BOOT;
	s_next_resync_ms = 0;
	s_weather_next_ms = 0;
	s_weather_pending = 0;
	s_esp_alive = 0;
	s_wifi_online = 0;

	snprintf(s_cwjap_cmd, sizeof(s_cwjap_cmd),
		"AT+CWJAP=\"%s\",\"%s\"", WIFI_SSID, WIFI_PASSWORD);

	ESP8266_Init();
	ESP8266_HardwareReset();
	AT_Engine_Init();
	WifiHttp_Init(WifiManager_OnHttpFinish);
	s_boot_ready_ms = BSP_GetTickMs() + 3500U;
	strcpy(s_status_text, "Init");
}

void WiFiManager_Process(void)
{
	AT_Engine_Process();
	WifiHttp_Process();
	WiFiManager_UpdateAliveFlag();

	if (WifiHttp_IsBusy() && s_wifi_state == WIFI_STATE_SYNC_TIME)
		WifiManager_SetHttpStatus(WifiHttp_GetJob());

	if (s_wifi_state == WIFI_STATE_READY && AT_Engine_IsIdle() && !WifiHttp_IsBusy() &&
		s_weather_pending)
	{
		s_weather_pending = 0U;
		s_wifi_state = WIFI_STATE_SYNC_TIME;
		WifiManager_SetHttpStatus(WIFI_HTTP_JOB_WEATHER);
		WifiHttp_StartWeather();
		return;
	}

	if (s_wifi_state == WIFI_STATE_BOOT && AT_Engine_IsIdle())
	{
		if ((int32_t)(BSP_GetTickMs() - s_boot_ready_ms) < 0)
			return;

		s_wifi_state = WIFI_STATE_CONNECTING;
		strcpy(s_status_text, "Connecting");
		printf("Connecting WiFi %s ...\r\n", WIFI_SSID);
		AT_Engine_RunScript(s_connect_steps,
			(uint8_t)(sizeof(s_connect_steps) / sizeof(s_connect_steps[0])),
			WiFiManager_OnConnectDone);
		return;
	}

	if ((s_wifi_state == WIFI_STATE_READY || s_wifi_state == WIFI_STATE_FAILED) &&
		AT_Engine_IsIdle() &&
		(int32_t)(BSP_GetTickMs() - s_next_resync_ms) >= 0)
	{
		if (s_wifi_state == WIFI_STATE_FAILED)
		{
			s_wifi_state = WIFI_STATE_CONNECTING;
			strcpy(s_status_text, "Reconnect");
			AT_Engine_RunScript(s_connect_steps,
				(uint8_t)(sizeof(s_connect_steps) / sizeof(s_connect_steps[0])),
				WiFiManager_OnConnectDone);
		}
		else
		{
			if (s_wifi_online && !WifiHttp_IsBusy())
			{
				s_wifi_state = WIFI_STATE_SYNC_TIME;
				if ((int32_t)(BSP_GetTickMs() - s_weather_next_ms) >= 0)
				{
					WifiManager_SetHttpStatus(WIFI_HTTP_JOB_WEATHER);
					WifiHttp_StartWeather();
				}
				else
				{
					WifiManager_SetHttpStatus(WIFI_HTTP_JOB_TIME);
					WifiHttp_StartTime();
				}
			}
			else if (!s_wifi_online)
			{
				s_wifi_state = WIFI_STATE_CONNECTING;
				strcpy(s_status_text, "Reconnect");
				AT_Engine_RunScript(s_connect_steps,
					(uint8_t)(sizeof(s_connect_steps) / sizeof(s_connect_steps[0])),
					WiFiManager_OnConnectDone);
			}
		}
	}
}

WiFiState WiFiManager_GetState(void)
{
	return s_wifi_state;
}

const char *WiFiManager_GetStateText(void)
{
	return s_status_text;
}

void WiFiManager_GetStatusBar(char *line1, char *line2, char *line3, uint16_t buf_size)
{
	const char *cmd;
	uint8_t step;
	uint8_t total;

	if (line1 == NULL || line2 == NULL || line3 == NULL || buf_size == 0U)
		return;

	WiFiTime_GetDisplay(line3, buf_size);

	if (AT_Engine_IsBusy())
	{
		step = (uint8_t)(AT_Engine_GetStepIndex() + 1U);
		total = AT_Engine_GetStepCount();
		cmd = WiFi_AbbrevCmd(AT_Engine_GetCurrentCmd());
		if (s_esp_alive)
			snprintf(line1, buf_size, "AT %u/%u %s", (unsigned)step, (unsigned)total, cmd);
		else
			snprintf(line1, buf_size, ".. %u/%u %s", (unsigned)step, (unsigned)total, cmd);
	}
	else if (WifiHttp_IsBusy())
	{
		snprintf(line1, buf_size, "HTTP %u", (unsigned)(WifiHttp_GetSiteIndex() + 1U));
	}
	else if (s_esp_alive)
	{
		snprintf(line1, buf_size, "OK r=%lu", (unsigned long)ESP8266_GetRxTotal());
	}
	else if (ESP8266_GetRxTotal() > 0U)
	{
		snprintf(line1, buf_size, "RX=%lu", (unsigned long)ESP8266_GetRxTotal());
	}
	else
	{
		snprintf(line1, buf_size, "!RX");
	}

	switch (s_wifi_state)
	{
	case WIFI_STATE_BOOT:
		snprintf(line2, buf_size, "W RST");
		break;
	case WIFI_STATE_CONNECTING:
		if (AT_Engine_IsBusy() && strncmp(AT_Engine_GetCurrentCmd(), "AT+CWJAP", 8) == 0)
			snprintf(line2, buf_size, "W AP");
		else
			snprintf(line2, buf_size, "W ...");
		break;
	case WIFI_STATE_SNTP_CFG:
		snprintf(line2, buf_size, "W NTP");
		break;
	case WIFI_STATE_SYNC_TIME:
		snprintf(line2, buf_size, WifiHttp_IsBusy() ? "W HTTP" : "W TIME");
		break;
	case WIFI_STATE_READY:
		if (s_wifi_online)
			snprintf(line2, buf_size, "W OK");
		else
			snprintf(line2, buf_size, "W RDY");
		break;
	case WIFI_STATE_FAILED:
	{
		AtEngineResult last = AT_Engine_GetLastResult();
		if (last == AT_ENGINE_TIMEOUT)
			snprintf(line2, buf_size, "W TO");
		else if (last == AT_ENGINE_ERROR)
			snprintf(line2, buf_size, "W NG");
		else
			snprintf(line2, buf_size, "W NG");
		break;
	}
	default:
		snprintf(line2, buf_size, "W ?");
		break;
	}
}
