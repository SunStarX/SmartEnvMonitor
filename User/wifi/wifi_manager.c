#include "./wifi/wifi_manager.h"
#include "./wifi/at_engine.h"
#include "./wifi/bsp_esp8266.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static WiFiState s_wifi_state = WIFI_STATE_BOOT;
static BeijingTime s_beijing_time;
static uint32_t s_next_resync_ms;
static uint32_t s_last_second_ms;
static uint32_t s_boot_ready_ms;
static char s_status_text[32];
static uint8_t s_esp_alive;
static uint8_t s_wifi_online;

static char s_cwjap_cmd[64];

/* ?? WiFi ????????? SNTP??SNTP ????????? WiFi ???? */
static AtCmdStep s_connect_steps[] =
{
	{ "AT",                 NULL,            NULL,           3000U, 3U },
	{ "ATE0",               "OK",            NULL,           3000U, 3U },
	{ "AT+GMR",             "SDK version",   "Bin version",  3000U, 1U },
	{ "AT+CWMODE=1",        "OK",            NULL,           5000U, 3U },
	{ "AT+CWQAP",           "OK",            "WIFI DISCONNECT", 5000U, 2U },
	{ s_cwjap_cmd,          "WIFI GOT IP",   "OK",           60000U, 1U }
};


static const char HTTP_REQ_BAIDU_ROOT[] =
	"HEAD / HTTP/1.1\r\n"
	"Host: www.baidu.com\r\n"
	"User-Agent: Mozilla/5.0\r\n"
	"Connection: close\r\n\r\n";
static const char HTTP_REQ_TAOBAO[] =
	"GET /rest/api3.do?api=mtop.common.getTimestamp HTTP/1.1\r\n"
	"Host: api.m.taobao.com\r\n"
	"User-Agent: Mozilla/5.0\r\n"
	"Connection: close\r\n\r\n";
static const char HTTP_REQ_BAIDU[] =
	"GET /success.txt HTTP/1.1\r\n"
	"Host: quanxi.baidu.com\r\n"
	"User-Agent: Mozilla/5.0\r\n"
	"Connection: close\r\n\r\n";

typedef struct
{
	const char *host;
	const char *req;
	uint16_t req_len;
} HttpTimeSite_t;

static const HttpTimeSite_t s_http_sites[] =
{
	{ "api.m.taobao.com",  HTTP_REQ_TAOBAO,     (uint16_t)(sizeof(HTTP_REQ_TAOBAO) - 1U) },
	{ "quanxi.baidu.com",  HTTP_REQ_BAIDU,      (uint16_t)(sizeof(HTTP_REQ_BAIDU) - 1U) },
	{ "www.baidu.com",     HTTP_REQ_BAIDU_ROOT, (uint16_t)(sizeof(HTTP_REQ_BAIDU_ROOT) - 1U) }
};

typedef enum
{
	HTTP_ST_MUX = 0,
	HTTP_ST_CIPMODE,
	HTTP_ST_CIPSTART,
	HTTP_ST_CIPSEND_CMD,
	HTTP_ST_WAIT_RESP,
	HTTP_ST_WAIT_CLOSE,
	HTTP_ST_CLOSE
} HttpTimeStep_t;

static HttpTimeStep_t s_http_step;
static uint8_t s_http_site_idx;
static uint8_t s_http_retry;
static uint8_t s_http_busy;
static uint32_t s_http_deadline;
static uint32_t s_http_last_rx_total;
static char s_http_cipstart[80];
static char s_http_cipsend[24];

static void WiFiTime_HttpStart(void);
static void WiFiTime_HttpProcess(void);
static void WiFiTime_HttpFinish(uint8_t ok);
static void WiFiTime_HttpAtSend(const char *cmd);
static void WiFiTime_HttpSendSiteStart(void);
static void WiFiTime_HttpFailStep(void);
static void WiFiTime_HttpTryNextSite(void);
static void WiFiTime_ApplyUnixUtc(uint32_t unix_sec);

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

static uint8_t WiFiTime_ParseMonth(const char *mon)
{
	static const char *names[] =
	{
		"Jan", "Feb", "Mar", "Apr", "May", "Jun",
		"Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
	};
	uint8_t i;

	for (i = 0; i < 12U; i++)
	{
		if (strncmp(mon, names[i], 3) == 0)
			return (uint8_t)(i + 1U);
	}
	return 0U;
}

static uint32_t WiFiTime_GmtToUnix(uint16_t year, uint8_t mon, uint8_t day,
	uint8_t hour, uint8_t min, uint8_t sec)
{
	static const uint8_t mdays[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	uint32_t t;
	uint16_t y;
	uint8_t m;

	t = sec + (uint32_t)min * 60U + (uint32_t)hour * 3600U;
	for (y = 1970U; y < year; y++)
	{
		if (((y % 4U) == 0U && (y % 100U) != 0U) || ((y % 400U) == 0U))
			t += 31622400U;
		else
			t += 31536000U;
	}
	for (m = 1U; m < mon; m++)
	{
		t += (uint32_t)mdays[m - 1U] * 86400U;
		if (m == 2U &&
		    (((year % 4U) == 0U && (year % 100U) != 0U) || ((year % 400U) == 0U)))
			t += 86400U;
	}
	t += (uint32_t)(day - 1U) * 86400U;
	return t;
}

static void WiFiTime_ParseHttpDate(const char *response)
{
	const char *p;
	int day;
	int year;
	int hour;
	int minute;
	int second;
	char mon[4];
	uint8_t mon_num;

	p = strstr(response, "Date: ");
	if (p == NULL)
		return;
	/* RFC1123: Date: Fri, 03 Jul 2026 15:49:05 GMT (weekday 后必有逗号) */
	if (sscanf(p, "Date: %*3s, %d %3s %d %d:%d:%d",
		&day, mon, &year, &hour, &minute, &second) != 6)
		return;
	mon_num = WiFiTime_ParseMonth(mon);
	if (mon_num == 0U)
		return;
	WiFiTime_ApplyUnixUtc(WiFiTime_GmtToUnix((uint16_t)year, mon_num, (uint8_t)day,
		(uint8_t)hour, (uint8_t)minute, (uint8_t)second));
}

static void WiFiTime_ApplyUnixUtc(uint32_t unix_sec)
{
	uint32_t beijing;
	uint32_t days;
	uint32_t sod;
	int32_t era;
	uint32_t doe;
	uint32_t yoe;
	uint32_t doy;
	uint32_t mp;
	uint32_t y;

	beijing = unix_sec + 8U * 3600U;
	days = beijing / 86400U;
	sod = beijing % 86400U;

	s_beijing_time.hour = (uint8_t)(sod / 3600U);
	s_beijing_time.minute = (uint8_t)((sod % 3600U) / 60U);
	s_beijing_time.second = (uint8_t)(sod % 60U);

	era = (int32_t)((days + 719468U) / 146097U);
	doe = (uint32_t)((days + 719468U) - (uint32_t)era * 146097U);
	yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
	y = yoe + (uint32_t)era * 400U;
	doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
	mp = (5U * doy + 2U) / 153U;
	s_beijing_time.day = (uint8_t)(doy - (153U * mp + 2U) / 5U + 1U);
	s_beijing_time.month = (uint8_t)(mp < 10U ? mp + 3U : mp - 9U);
	if (mp >= 10U)
		y++;
	s_beijing_time.year = (uint16_t)y;
	s_beijing_time.valid = 1;
	s_last_second_ms = BSP_GetTickMs();
}

static void WiFiTime_Invalidate(void)
{
	s_beijing_time.valid = 0;
}

static uint8_t WiFiTime_IsPlausible(void)
{
	if (!s_beijing_time.valid)
		return 0U;
	if (s_beijing_time.year < 2024U || s_beijing_time.year > 2036U)
		return 0U;
	if (s_beijing_time.month < 1U || s_beijing_time.month > 12U)
		return 0U;
	if (s_beijing_time.day < 1U || s_beijing_time.day > 31U)
		return 0U;
	if (s_beijing_time.hour > 23U || s_beijing_time.minute > 59U || s_beijing_time.second > 59U)
		return 0U;
	return 1U;
}

static void WiFiTime_ParseTaobao(const char *response)
{
	const char *p;
	unsigned long ms;

	p = strstr(response, "\"t\":\"");
	if (p == NULL)
		p = strstr(response, "\"t\":");
	if (p == NULL)
		return;

	p = strchr(p, ':');
	if (p == NULL)
		return;
	p++;
	while (*p == '\"' || *p == ' ')
		p++;
	ms = strtoul(p, NULL, 10);
	if (ms < 1700000000000UL || ms > 2000000000000UL)
		return;
	WiFiTime_ApplyUnixUtc((uint32_t)(ms / 1000UL));
}

static void WiFiTime_ParsePlainMs(const char *response)
{
	const char *p;
	unsigned long ms;
	uint8_t digits;
	const char *q;

	for (p = response; *p != '\0'; p++)
	{
		if (*p < '0' || *p > '9')
			continue;

		digits = 0;
		q = p;
		while (*q >= '0' && *q <= '9' && digits < 14U)
		{
			digits++;
			q++;
		}
		if (digits < 13U)
			continue;

		ms = strtoul(p, NULL, 10);
		if (ms >= 1700000000000UL && ms <= 2000000000000UL)
		{
			WiFiTime_ApplyUnixUtc((uint32_t)(ms / 1000UL));
			return;
		}
	}
}

static void WiFiTime_ParseWorldTimeApi(const char *response)
{
	const char *p;
	int year;
	int month;
	int day;
	int hour;
	int minute;
	int second;

	p = strstr(response, "datetime\":\"");
	if (p == NULL)
		return;

	p += 11;
	if (sscanf(p, "%d-%d-%dT%d:%d:%d",
		&year, &month, &day, &hour, &minute, &second) != 6)
		return;

	s_beijing_time.year = (uint16_t)year;
	s_beijing_time.month = (uint8_t)month;
	s_beijing_time.day = (uint8_t)day;
	s_beijing_time.hour = (uint8_t)hour;
	s_beijing_time.minute = (uint8_t)minute;
	s_beijing_time.second = (uint8_t)second;
	s_beijing_time.valid = 1;
	s_last_second_ms = BSP_GetTickMs();
}

static uint8_t WiFiTime_HttpResponseReady(const char *snap);

static uint8_t WiFiTime_HttpResponseReady(const char *snap)
{
	const char *date;
	const char *gmt;

	if (snap == NULL || snap[0] == '\0')
		return 0U;

	date = strstr(snap, "Date: ");
	if (date != NULL)
	{
		gmt = strstr(date, "GMT");
		if (gmt != NULL)
			return 1U;
	}

	if (strstr(snap, "\"t\":") != NULL)
		return 1U;

	if (strstr(snap, "datetime\":\"") != NULL)
		return 1U;

	if (strstr(snap, "HTTP/1.") != NULL && strstr(snap, "\r\n\r\n") != NULL)
		return 1U;

	return 0U;
}

static void WiFiTime_TryParseHttp(const char *response)
{
	WiFiTime_Invalidate();

	if (strstr(response, "Date: ") != NULL)
	{
		WiFiTime_ParseHttpDate(response);
		if (WiFiTime_IsPlausible())
			return;
		WiFiTime_Invalidate();
	}

	if (strstr(response, "\"t\":") != NULL)
	{
		WiFiTime_ParseTaobao(response);
		if (WiFiTime_IsPlausible())
			return;
		WiFiTime_Invalidate();
	}

	if (strstr(response, "datetime\":\"") != NULL)
	{
		WiFiTime_ParseWorldTimeApi(response);
		if (WiFiTime_IsPlausible())
			return;
		WiFiTime_Invalidate();
	}

	if (strstr(response, "sysTime2") != NULL || strstr(response, "<html") == NULL)
	{
		WiFiTime_ParsePlainMs(response);
		if (WiFiTime_IsPlausible())
			return;
		WiFiTime_Invalidate();
	}
}

static void WiFiTime_HttpTryNextSite(void)
{
	uint8_t site_count;

	site_count = (uint8_t)(sizeof(s_http_sites) / sizeof(s_http_sites[0]));
	if (s_http_site_idx + 1U < site_count)
	{
		s_http_site_idx++;
		ESP8266_RxFlush();
		WiFiTime_HttpAtSend("AT+CIPCLOSE");
		s_http_step = HTTP_ST_WAIT_CLOSE;
		s_http_deadline = BSP_GetTickMs() + 4000U;
	}
	else
	{
		WiFiTime_HttpFailStep();
	}
}

static void WiFiTime_HttpAtSend(const char *cmd)
{
	ESP8266_SendString(cmd);
	ESP8266_SendString("\r\n");
}

static void WiFiTime_HttpSendSiteStart(void)
{
	const HttpTimeSite_t *site;

	if (s_http_site_idx >= (uint8_t)(sizeof(s_http_sites) / sizeof(s_http_sites[0])))
	{
		WiFiTime_HttpFinish(0);
		return;
	}

	site = &s_http_sites[s_http_site_idx];
	snprintf(s_http_cipstart, sizeof(s_http_cipstart),
		"AT+CIPSTART=\"TCP\",\"%s\",80", site->host);
	snprintf(s_http_cipsend, sizeof(s_http_cipsend),
		"AT+CIPSEND=%u", (unsigned)site->req_len);

	ESP8266_RxFlush();
	WiFiTime_HttpAtSend(s_http_cipstart);
	s_http_step = HTTP_ST_CIPSTART;
	s_http_deadline = BSP_GetTickMs() + 20000U;
	printf("HTTP time: %s\r\n", site->host);
}

static void WiFiTime_PrintSynced(const char *via)
{
	if (!s_beijing_time.valid)
		return;

	printf("Beijing time synced (%s): %04u-%02u-%02u %02u:%02u:%02u\r\n",
		(via != NULL) ? via : "HTTP",
		(unsigned)s_beijing_time.year,
		(unsigned)s_beijing_time.month,
		(unsigned)s_beijing_time.day,
		(unsigned)s_beijing_time.hour,
		(unsigned)s_beijing_time.minute,
		(unsigned)s_beijing_time.second);
}

static void WiFiTime_HttpFinish(uint8_t ok)
{
	char snap[ESP8266_RX_BUF_SIZE];

	s_http_busy = 0;
	if (ok && s_beijing_time.valid && WiFiTime_IsPlausible())
	{
		WiFiTime_PrintSynced("HTTP");
		strcpy(s_status_text, "TimeOK");
	}
	else if (ok && s_beijing_time.valid)
	{
		WiFiTime_Invalidate();
		ESP8266_RxSnapshot(snap, sizeof(snap));
		printf("HTTP time rejected (invalid parse)\r\n");
		printf("RX: %.160s\r\n", snap);
		strcpy(s_status_text, "TimeFail");
	}
	else
	{
		ESP8266_RxSnapshot(snap, sizeof(snap));
		printf("HTTP time failed\r\n");
		printf("RX: %.320s\r\n", snap);
		strcpy(s_status_text, "TimeFail");
	}

	s_wifi_state = WIFI_STATE_READY;
	s_next_resync_ms = BSP_GetTickMs() + 60000U;
}

static void WiFiTime_HttpFailStep(void)
{
	if (s_http_retry < 1U)
	{
		s_http_retry++;
		s_http_site_idx = 0U;
		ESP8266_RxFlush();
		WiFiTime_HttpAtSend("AT+CIPCLOSE");
		s_http_step = HTTP_ST_WAIT_CLOSE;
		s_http_deadline = BSP_GetTickMs() + 4000U;
		return;
	}
	WiFiTime_HttpFinish(0);
}

static void WiFiTime_HttpStart(void)
{
	if (s_http_busy)
		return;

	s_beijing_time.valid = 0;
	s_http_busy = 1;
	s_http_step = HTTP_ST_MUX;
	s_http_site_idx = 0;
	s_http_retry = 0;
	s_http_last_rx_total = 0;
	s_wifi_state = WIFI_STATE_SYNC_TIME;
	strcpy(s_status_text, "HttpTime");

	ESP8266_RxFlush();
	WiFiTime_HttpAtSend("AT+CIPMUX=0");
	s_http_deadline = BSP_GetTickMs() + 5000U;
}

static void WiFiTime_HttpProcess(void)
{
	const HttpTimeSite_t *site;
	char snap[ESP8266_RX_BUF_SIZE];
	uint32_t now;

	if (!s_http_busy)
		return;

	now = BSP_GetTickMs();
	if ((int32_t)(now - s_http_deadline) >= 0)
	{
		WiFiTime_HttpFailStep();
		return;
	}

	switch (s_http_step)
	{
	case HTTP_ST_MUX:
		if (ESP8266_RxContains("OK") ||
		    ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			ESP8266_RxFlush();
			WiFiTime_HttpAtSend("AT+CIPMODE=0");
			s_http_step = HTTP_ST_CIPMODE;
			s_http_deadline = now + 5000U;
		}
		break;

	case HTTP_ST_CIPMODE:
		if (ESP8266_RxContains("OK") ||
		    ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
			WiFiTime_HttpSendSiteStart();
		break;

	case HTTP_ST_CIPSTART:
		if (ESP8266_RxContains("CONNECT") || ESP8266_RxContains(",CONNECT"))
		{
			ESP8266_RxFlush();
			WiFiTime_HttpAtSend(s_http_cipsend);
			s_http_step = HTTP_ST_CIPSEND_CMD;
			s_http_deadline = now + 8000U;
		}
		else if (ESP8266_RxContains("ALREADY CONNECT"))
		{
			WiFiTime_HttpAtSend("AT+CIPCLOSE");
			s_http_deadline = now + 3000U;
		}
		else if (ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			ESP8266_RxSnapshot(snap, sizeof(snap));
			printf("CIPSTART fail %s\r\n", s_http_sites[s_http_site_idx].host);
			printf("RX: %.80s\r\n", snap);
			WiFiTime_HttpTryNextSite();
		}
		break;

	case HTTP_ST_CIPSEND_CMD:
		if (ESP8266_RxContains(">"))
		{
			site = &s_http_sites[s_http_site_idx];
			s_http_last_rx_total = ESP8266_GetRxTotal();
			ESP8266_SendBytes((const uint8_t *)site->req, site->req_len);
			s_http_step = HTTP_ST_WAIT_RESP;
			s_http_deadline = now + 15000U;
		}
		else if (ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			WiFiTime_HttpFailStep();
		}
		break;

	case HTTP_ST_WAIT_RESP:
	{
		uint32_t rx_total = ESP8266_GetRxTotal();

		if (rx_total != s_http_last_rx_total)
		{
			s_http_last_rx_total = rx_total;
			s_http_deadline = now + 3000U;
		}

		ESP8266_RxSnapshot(snap, sizeof(snap));
		if (WiFiTime_HttpResponseReady(snap))
		{
			WiFiTime_TryParseHttp(snap);
			if (WiFiTime_IsPlausible())
			{
				s_http_step = HTTP_ST_CLOSE;
				WiFiTime_HttpAtSend("AT+CIPCLOSE");
				s_http_deadline = now + 5000U;
				break;
			}
		}
		if (ESP8266_RxContains("CLOSED"))
			WiFiTime_HttpTryNextSite();
		break;
	}

	case HTTP_ST_WAIT_CLOSE:
		if (ESP8266_RxContains("OK") || ESP8266_RxContains("CLOSED") ||
		    ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			if (s_http_retry > 0U && s_http_site_idx == 0U)
			{
				s_http_step = HTTP_ST_MUX;
				ESP8266_RxFlush();
				WiFiTime_HttpAtSend("AT+CIPMUX=0");
				s_http_deadline = now + 5000U;
			}
			else
			{
				WiFiTime_HttpSendSiteStart();
			}
		}
		break;

	case HTTP_ST_CLOSE:
		if (ESP8266_RxContains("OK") || ESP8266_RxContains("CLOSED") ||
		    ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
			WiFiTime_HttpFinish(WiFiTime_IsPlausible() ? 1U : 0U);
		break;

	default:
		break;
	}
}

static void WiFiTime_AddOneSecond(void)
{
	if (!s_beijing_time.valid)
		return;

	s_beijing_time.second++;
	if (s_beijing_time.second < 60U)
		return;
	s_beijing_time.second = 0;
	s_beijing_time.minute++;
	if (s_beijing_time.minute < 60U)
		return;
	s_beijing_time.minute = 0;
	s_beijing_time.hour++;
	if (s_beijing_time.hour < 24U)
		return;
	s_beijing_time.hour = 0;
}

static void WiFiManager_OnConnectDone(AtEngineResult result)
{
	if (result == AT_ENGINE_OK)
	{
		s_wifi_online = 1;
		strcpy(s_status_text, "WiFiOK");
		printf("WiFi connected: %s\r\n", WIFI_SSID);
		printf("Use HTTP for time (no SNTP on this module)\r\n");
		WiFiTime_HttpStart();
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
	memset(&s_beijing_time, 0, sizeof(s_beijing_time));
	strcpy(s_status_text, "Init");
	s_wifi_state = WIFI_STATE_BOOT;
	s_next_resync_ms = 0;
	s_last_second_ms = 0;
	s_esp_alive = 0;
	s_wifi_online = 0;
	s_http_busy = 0;

	snprintf(s_cwjap_cmd, sizeof(s_cwjap_cmd),
		"AT+CWJAP=\"%s\",\"%s\"", WIFI_SSID, WIFI_PASSWORD);

	ESP8266_Init();
	ESP8266_HardwareReset();
	AT_Engine_Init();
	s_boot_ready_ms = BSP_GetTickMs() + 3500U;
	strcpy(s_status_text, "Init");
}

void WiFiManager_Process(void)
{
	AT_Engine_Process();
	WiFiTime_HttpProcess();
	WiFiManager_UpdateAliveFlag();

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
			if (s_wifi_online && !s_http_busy)
				WiFiTime_HttpStart();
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

uint8_t WiFiTime_IsValid(void)
{
	return s_beijing_time.valid;
}

const BeijingTime *WiFiTime_Get(void)
{
	return &s_beijing_time;
}

void WiFiTime_GetDisplay(char *buf, uint16_t buf_size)
{
	if (buf == NULL || buf_size == 0U)
		return;

	if (!s_beijing_time.valid)
	{
		snprintf(buf, buf_size, "----/--/-- --:--:--");
		return;
	}

	snprintf(buf, buf_size, "%04u-%02u-%02u %02u:%02u:%02u",
		(unsigned)s_beijing_time.year,
		(unsigned)s_beijing_time.month,
		(unsigned)s_beijing_time.day,
		(unsigned)s_beijing_time.hour,
		(unsigned)s_beijing_time.minute,
		(unsigned)s_beijing_time.second);
}

void WiFiTime_GetClock(char *buf, uint16_t buf_size)
{
	if (buf == NULL || buf_size == 0U)
		return;

	if (!s_beijing_time.valid)
	{
		snprintf(buf, buf_size, "--:--:--");
		return;
	}

	snprintf(buf, buf_size, "%02u:%02u:%02u",
		(unsigned)s_beijing_time.hour,
		(unsigned)s_beijing_time.minute,
		(unsigned)s_beijing_time.second);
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
	else if (s_http_busy)
	{
		snprintf(line1, buf_size, "HTTP %u", (unsigned)(s_http_site_idx + 1U));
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
		snprintf(line2, buf_size, s_http_busy ? "W HTTP" : "W TIME");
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

void WiFiTime_Tick(void)
{
	uint32_t now;

	if (!s_beijing_time.valid)
		return;

	now = BSP_GetTickMs();
	if ((now - s_last_second_ms) >= 1000U)
	{
		s_last_second_ms += 1000U;
		WiFiTime_AddOneSecond();
	}
}
