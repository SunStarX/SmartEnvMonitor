#include "./wifi/wifi_manager.h"
#include "./wifi/at_engine.h"
#include "./wifi/bsp_esp8266.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static WiFiState s_wifi_state = WIFI_STATE_BOOT;
static BeijingTime s_beijing_time;
static WiFiWeatherInfo s_weather_info;
static uint32_t s_next_resync_ms;
static uint32_t s_weather_next_ms;
static uint8_t s_weather_pending;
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
static const char HTTP_REQ_WEATHER[] =
	"GET /v1/forecast?latitude=22.6841&longitude=113.9439"
	"&timezone=Asia%2FShanghai"
	"&current=temperature_2m,relative_humidity_2m,weather_code,"
	"apparent_temperature,wind_speed_10m"
	"&daily=temperature_2m_max,temperature_2m_min,sunrise,sunset HTTP/1.1\r\n"
	"Host: api.open-meteo.com\r\n"
	"User-Agent: Mozilla/5.0\r\n"
	"Connection: close\r\n\r\n";
static const char HTTP_REQ_AQI[] =
	"GET /v1/air-quality?latitude=22.6841&longitude=113.9439"
	"&timezone=Asia%2FShanghai&current=us_aqi,pm2_5 HTTP/1.1\r\n"
	"Host: air-quality-api.open-meteo.com\r\n"
	"User-Agent: Mozilla/5.0\r\n"
	"Connection: close\r\n\r\n";

typedef enum
{
	HTTP_JOB_TIME = 0,
	HTTP_JOB_WEATHER,
	HTTP_JOB_AQI
} HttpJob_t;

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

static const HttpTimeSite_t s_weather_site =
{
	"api.open-meteo.com",
	HTTP_REQ_WEATHER,
	(uint16_t)(sizeof(HTTP_REQ_WEATHER) - 1U)
};

static const HttpTimeSite_t s_aqi_site =
{
	"air-quality-api.open-meteo.com",
	HTTP_REQ_AQI,
	(uint16_t)(sizeof(HTTP_REQ_AQI) - 1U)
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
static HttpJob_t s_http_job;
static uint8_t s_http_site_idx;
static uint8_t s_http_retry;
static uint8_t s_http_busy;
static uint32_t s_http_deadline;
static uint32_t s_http_last_rx_total;
static char s_http_cipstart[80];
static char s_http_cipsend[24];

#define WIFI_HTTP_LOG_CHUNK   384U
#define WIFI_HTTP_PAYLOAD_BUF 1536U

static char s_http_resp_snap[ESP8266_RX_BUF_SIZE];
static char s_http_stream[ESP8266_RX_BUF_SIZE];
static char s_http_payload[WIFI_HTTP_PAYLOAD_BUF];
static uint16_t s_http_resp_len;

static void WiFiHttp_KeepResponse(const char *snap);
static void WiFiHttp_LogRaw(const char *tag, const char *snap);
static uint16_t WiFiHttp_CleanStream(const char *snap, char *out, uint16_t out_sz);
static uint8_t WiFiHttp_IsChunked(const char *stream);
static uint16_t WiFiHttp_CopyPayload(const char *snap, char *out, uint16_t out_sz);
static uint32_t WiFiHttp_IdleMs(HttpJob_t job);
static void WiFiWeather_LogParsed(void);
static void WiFiAqi_LogParsed(void);
static void WiFiWeather_HttpStart(void);
static void WiFiAqi_HttpChainStart(void);
static void WiFiAqi_Parse(const char *response);
static uint8_t WiFiAqi_HttpResponseReady(const char *snap);
static void WiFiTime_HttpProcess(void);
static void WiFiTime_HttpFinish(uint8_t ok);
static void WiFiTime_HttpAtSend(const char *cmd);
static void WiFiTime_HttpSendSiteStart(void);
static void WiFiTime_HttpFailStep(void);
static void WiFiTime_HttpTryNextSite(void);
static void WiFiTime_ApplyUnixUtc(uint32_t unix_sec);
static const HttpTimeSite_t *WiFiHttp_CurrentSite(void);

static void WiFiHttp_KeepResponse(const char *snap)
{
	uint16_t n;

	if (snap == NULL)
	{
		s_http_resp_len = 0U;
		return;
	}

	n = (uint16_t)strlen(snap);
	if (n >= ESP8266_RX_BUF_SIZE)
		n = ESP8266_RX_BUF_SIZE - 1U;
	memcpy(s_http_resp_snap, snap, n);
	s_http_resp_snap[n] = '\0';
	s_http_resp_len = n;
}

static void WiFiHttp_LogSection(const char *title, const char *data)
{
	uint16_t len;
	uint16_t i;

	if (data == NULL || data[0] == '\0')
	{
		printf("%s (empty)\r\n", title);
		return;
	}

	len = (uint16_t)strlen(data);
	printf("%s (%u bytes)\r\n", title, (unsigned)len);
	for (i = 0; i < len; i += WIFI_HTTP_LOG_CHUNK)
	{
		uint16_t n = len - i;

		if (n > WIFI_HTTP_LOG_CHUNK)
			n = WIFI_HTTP_LOG_CHUNK;
		printf("%.*s", (int)n, data + i);
	}
	printf("\r\n");
}

static void WiFiHttp_LogRaw(const char *tag, const char *snap)
{
	if (tag == NULL)
		tag = "unknown";

	printf("======== HTTP %s RX begin ========\r\n", tag);
	if (snap == NULL || snap[0] == '\0')
	{
		printf("(empty)\r\n");
		printf("======== HTTP %s RX end ========\r\n", tag);
		return;
	}

	WiFiHttp_LogSection("RAW", snap);

	if (WiFiHttp_CleanStream(snap, s_http_stream, sizeof(s_http_stream)) > 0U)
		WiFiHttp_LogSection("STREAM", s_http_stream);

	if (WiFiHttp_CopyPayload(snap, s_http_payload, sizeof(s_http_payload)) > 0U)
		WiFiHttp_LogSection("JSON", s_http_payload);

	printf("======== HTTP %s RX end ========\r\n", tag);
}

static const char *WiFiHttp_IpdPayload(const char *ipd)
{
	const char *p;

	if (ipd == NULL || strncmp(ipd, "+IPD,", 5) != 0)
		return NULL;

	p = ipd + 5;
	while (*p >= '0' && *p <= '9')
		p++;
	if (*p == ',')
	{
		p++;
		while (*p >= '0' && *p <= '9')
			p++;
	}
	if (*p != ':')
		return NULL;

	return p + 1;
}

static uint16_t WiFiHttp_CleanStream(const char *snap, char *out, uint16_t out_sz)
{
	const char *p;
	const char *snap_end;
	uint16_t n;

	if (snap == NULL || out == NULL || out_sz < 2U)
		return 0U;

	out[0] = '\0';
	if (snap[0] == '\0')
		return 0U;

	snap_end = snap + strlen(snap);
	p = snap;
	n = 0U;

	while (p < snap_end)
	{
		const char *ipd = strstr(p, "+IPD,");
		const char *payload;
		const char *next;
		const char *term;
		uint16_t copy_len;

		if (ipd == NULL || ipd >= snap_end)
			break;

		payload = WiFiHttp_IpdPayload(ipd);
		if (payload == NULL)
		{
			p = ipd + 5U;
			continue;
		}

		next = strstr(payload, "+IPD,");
		term = strstr(payload, "CLOSED");
		if (next != NULL && (term == NULL || next < term))
			copy_len = (uint16_t)(next - payload);
		else if (term != NULL)
		{
			copy_len = (uint16_t)(term - payload);
			while (copy_len > 0U
				&& (payload[copy_len - 1U] == '\r' || payload[copy_len - 1U] == '\n'))
				copy_len--;
		}
		else
			copy_len = (uint16_t)(snap_end - payload);

		if (copy_len > 0U)
		{
			if (n + copy_len >= out_sz)
				copy_len = out_sz - n - 1U;
			memcpy(out + n, payload, copy_len);
			n = (uint16_t)(n + copy_len);
			out[n] = '\0';
		}

		p = (next != NULL) ? next : snap_end;
	}

	if (n == 0U && strstr(snap, "HTTP/1.") != NULL)
	{
		const char *term = strstr(snap, "CLOSED");
		uint16_t copy_len;

		copy_len = (term != NULL) ? (uint16_t)(term - snap) : (uint16_t)(snap_end - snap);
		if (copy_len >= out_sz)
			copy_len = out_sz - 1U;
		memcpy(out, snap, copy_len);
		out[copy_len] = '\0';
		return copy_len;
	}

	return n;
}

static uint8_t WiFiHttp_IsChunked(const char *stream)
{
	if (stream == NULL)
		return 0U;
	return (strstr(stream, "Transfer-Encoding: chunked") != NULL) ? 1U : 0U;
}

static uint16_t WiFiHttp_DecodeChunked(const char *body, const char *stream_end,
	char *out, uint16_t out_sz)
{
	const char *p;
	uint16_t n;

	p = body;
	n = 0U;
	while (p != NULL && p < stream_end && *p != '\0' && n + 1U < out_sz)
	{
		char *endptr;
		unsigned long csz;
		const char *line_end;

		line_end = strstr(p, "\r\n");
		if (line_end == NULL || line_end >= stream_end)
			break;

		csz = strtoul(p, &endptr, 16);
		if (endptr == p)
			break;
		if (csz == 0UL)
			break;

		p = line_end + 2;
		if (p + csz > stream_end)
			break;

		if (csz > (unsigned long)(out_sz - n - 1U))
			csz = (unsigned long)(out_sz - n - 1U);

		memcpy(out + n, p, (size_t)csz);
		n = (uint16_t)(n + csz);
		p += csz;
		if (p + 2U <= stream_end && p[0] == '\r' && p[1] == '\n')
			p += 2;
	}
	out[n] = '\0';
	return n;
}

static uint16_t WiFiHttp_CopyPayload(const char *snap, char *out, uint16_t out_sz)
{
	const char *body;
	const char *stream_end;
	uint16_t slen;

	if (snap == NULL || out == NULL || out_sz < 2U)
		return 0U;

	out[0] = '\0';
	slen = WiFiHttp_CleanStream(snap, s_http_stream, sizeof(s_http_stream));
	if (slen == 0U)
		return 0U;

	stream_end = s_http_stream + slen;
	body = strstr(s_http_stream, "\r\n\r\n");
	if (body == NULL)
		return 0U;
	body += 4;

	if (WiFiHttp_IsChunked(s_http_stream))
		return WiFiHttp_DecodeChunked(body, stream_end, out, out_sz);

	if ((uint16_t)(stream_end - body) >= out_sz)
	{
		memcpy(out, body, out_sz - 1U);
		out[out_sz - 1U] = '\0';
		return out_sz - 1U;
	}

	memcpy(out, body, (size_t)(stream_end - body));
	out[stream_end - body] = '\0';
	return (uint16_t)(stream_end - body);
}

static uint32_t WiFiHttp_IdleMs(HttpJob_t job)
{
	if (job == HTTP_JOB_TIME)
		return 3000U;
	if (job == HTTP_JOB_AQI)
		return 12000U;
	return 8000U;
}

static void WiFiTime_HttpStart(void);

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

static uint8_t WiFiWeather_IsPlausible(void)
{
	if (!s_weather_info.valid)
		return 0U;
	if (s_weather_info.temp < -20 || s_weather_info.temp > 55)
		return 0U;
	if (s_weather_info.humi > 100U)
		return 0U;
	return 1U;
}

static void WiFiWeather_LogParsed(void)
{
	printf("Parse wx: valid=%u temp=%dC humi=%u%% code=%u\r\n",
		(unsigned)s_weather_info.valid,
		(int)s_weather_info.temp,
		(unsigned)s_weather_info.humi,
		(unsigned)s_weather_info.code);

	if (s_weather_info.apparent_valid)
		printf("Parse wx: feel=%dC\r\n", (int)s_weather_info.apparent);
	else
		printf("Parse wx: feel=--\r\n");

	if (s_weather_info.wind_valid)
		printf("Parse wx: wind=%u.%u km/h\r\n",
			(unsigned)(s_weather_info.wind_x10 / 10U),
			(unsigned)(s_weather_info.wind_x10 % 10U));
	else
		printf("Parse wx: wind=--\r\n");

	if (s_weather_info.temp_range_valid)
		printf("Parse wx: hi=%dC lo=%dC\r\n",
			(int)s_weather_info.temp_max, (int)s_weather_info.temp_min);
	else
		printf("Parse wx: hi/lo=--\r\n");

	if (s_weather_info.sun_valid)
		printf("Parse wx: sun=%02u:%02u-%02u:%02u\r\n",
			(unsigned)s_weather_info.sun_rise_h, (unsigned)s_weather_info.sun_rise_m,
			(unsigned)s_weather_info.sun_set_h, (unsigned)s_weather_info.sun_set_m);
	else
		printf("Parse wx: sun=--\r\n");
}

static void WiFiAqi_LogParsed(void)
{
	if (s_weather_info.aqi_valid)
		printf("Parse aqi: AQI=%u\r\n", (unsigned)s_weather_info.aqi);
	else
		printf("Parse aqi: AQI=--\r\n");

	if (s_weather_info.pm25_valid)
		printf("Parse aqi: PM2.5=%u\r\n", (unsigned)s_weather_info.pm25);
	else
		printf("Parse aqi: PM2.5=--\r\n");
}

static const char *WiFiJson_ValueAfter(const char *block, const char *key)
{
	const char *p;
	size_t key_len;

	if (block == NULL || key == NULL)
		return NULL;

	key_len = strlen(key);
	p = strstr(block, key);
	if (p == NULL)
		return NULL;

	p += key_len;
	if (*p != ':')
		return NULL;

	return p + 1;
}

static int8_t WiFiWeather_RoundTemp(float temp_f)
{
	return (int8_t)(temp_f + (temp_f >= 0.0f ? 0.5f : -0.5f));
}

static uint8_t WiFiJson_ParseFirstFloat(const char *block, const char *key, float *out)
{
	const char *p;

	if (block == NULL || key == NULL || out == NULL)
		return 0U;

	p = WiFiJson_ValueAfter(block, key);
	if (p == NULL)
		return 0U;
	if (sscanf(p, "[%f", out) == 1 || sscanf(p, "%f", out) == 1)
		return 1U;
	return 0U;
}

static void WiFiWeather_ParseDaily(const char *response)
{
	const char *daily;
	float max_f;
	float min_f;
	const char *p;
	unsigned rise_h;
	unsigned rise_m;
	unsigned set_h;
	unsigned set_m;

	s_weather_info.temp_range_valid = 0U;
	s_weather_info.sun_valid = 0U;

	daily = strstr(response, "\"daily\":");
	if (daily == NULL)
		return;

	if (WiFiJson_ParseFirstFloat(daily, "\"temperature_2m_max\"", &max_f)
		&& WiFiJson_ParseFirstFloat(daily, "\"temperature_2m_min\"", &min_f))
	{
		s_weather_info.temp_max = WiFiWeather_RoundTemp(max_f);
		s_weather_info.temp_min = WiFiWeather_RoundTemp(min_f);
		s_weather_info.temp_range_valid = 1U;
	}

	p = WiFiJson_ValueAfter(daily, "\"sunrise\"");
	if (p != NULL
		&& sscanf(p, "[\"%*4u-%*2u-%*2uT%2u:%2u", &rise_h, &rise_m) == 2)
	{
		s_weather_info.sun_rise_h = (uint8_t)rise_h;
		s_weather_info.sun_rise_m = (uint8_t)rise_m;
		p = WiFiJson_ValueAfter(daily, "\"sunset\"");
		if (p != NULL
			&& sscanf(p, "[\"%*4u-%*2u-%*2uT%2u:%2u", &set_h, &set_m) == 2)
		{
			s_weather_info.sun_set_h = (uint8_t)set_h;
			s_weather_info.sun_set_m = (uint8_t)set_m;
			s_weather_info.sun_valid = 1U;
		}
	}
}

static void WiFiWeather_Parse(const char *response)
{
	const char *cur;
	const char *p;
	float temp_f;
	float apparent_f;
	float wind_f;
	int humi;
	int code;
	uint8_t got_temp;
	uint8_t got_code;

	s_weather_info.valid = 0U;
	s_weather_info.apparent_valid = 0U;
	s_weather_info.wind_valid = 0U;
	got_temp = 0U;
	got_code = 0U;

	if (WiFiHttp_CopyPayload(response, s_http_payload, sizeof(s_http_payload)) == 0U)
	{
		printf("Parse wx: payload empty\r\n");
		return;
	}

	cur = strstr(s_http_payload, "\"current\":");
	if (cur == NULL)
	{
		printf("Parse wx: no current block\r\n");
		return;
	}

	p = WiFiJson_ValueAfter(cur, "\"temperature_2m\"");
	if (p != NULL && sscanf(p, "%f", &temp_f) == 1)
	{
		s_weather_info.temp = WiFiWeather_RoundTemp(temp_f);
		got_temp = 1U;
	}

	p = WiFiJson_ValueAfter(cur, "\"relative_humidity_2m\"");
	if (p != NULL && sscanf(p, "%d", &humi) == 1)
		s_weather_info.humi = (uint8_t)humi;

	p = WiFiJson_ValueAfter(cur, "\"weather_code\"");
	if (p != NULL && sscanf(p, "%d", &code) == 1)
	{
		s_weather_info.code = (uint8_t)code;
		got_code = 1U;
	}

	p = WiFiJson_ValueAfter(cur, "\"apparent_temperature\"");
	if (p != NULL && sscanf(p, "%f", &apparent_f) == 1)
	{
		s_weather_info.apparent = WiFiWeather_RoundTemp(apparent_f);
		s_weather_info.apparent_valid = 1U;
	}

	p = WiFiJson_ValueAfter(cur, "\"wind_speed_10m\"");
	if (p != NULL && sscanf(p, "%f", &wind_f) == 1 && wind_f >= 0.0f)
	{
		s_weather_info.wind_x10 = (uint16_t)(wind_f * 10.0f + 0.5f);
		s_weather_info.wind_valid = 1U;
	}

	if (got_temp && got_code)
		s_weather_info.valid = 1U;

	WiFiWeather_ParseDaily(s_http_payload);
	WiFiWeather_LogParsed();
}

static void WiFiAqi_Parse(const char *response)
{
	const char *cur;
	const char *p;
	int aqi;
	float pm25_f;

	s_weather_info.aqi_valid = 0U;
	s_weather_info.pm25_valid = 0U;

	if (WiFiHttp_CopyPayload(response, s_http_payload, sizeof(s_http_payload)) == 0U)
	{
		printf("Parse aqi: payload empty\r\n");
		return;
	}

	cur = strstr(s_http_payload, "\"current\":");
	if (cur == NULL)
	{
		printf("Parse aqi: no current block\r\n");
		return;
	}

	p = WiFiJson_ValueAfter(cur, "\"us_aqi\"");
	if (p != NULL && sscanf(p, "%d", &aqi) == 1 && aqi >= 0 && aqi <= 500)
	{
		s_weather_info.aqi = (uint16_t)aqi;
		s_weather_info.aqi_valid = 1U;
	}

	p = WiFiJson_ValueAfter(cur, "\"pm2_5\"");
	if (p != NULL && sscanf(p, "%f", &pm25_f) == 1 && pm25_f >= 0.0f)
	{
		s_weather_info.pm25 = (uint16_t)(pm25_f + 0.5f);
		s_weather_info.pm25_valid = 1U;
	}

	WiFiAqi_LogParsed();
}

static uint8_t WiFiAqi_HttpResponseReady(const char *snap)
{
	if (WiFiHttp_CopyPayload(snap, s_http_payload, sizeof(s_http_payload)) == 0U)
		return 0U;
	if (strstr(s_http_payload, "\"current\":") == NULL)
		return 0U;
	if (strstr(s_http_payload, "\"us_aqi\":") == NULL)
		return 0U;
	if (strstr(s_http_payload, "\"pm2_5\":") == NULL)
		return 0U;
	return 1U;
}

static uint8_t WiFiWeather_HttpResponseReady(const char *snap)
{
	if (WiFiHttp_CopyPayload(snap, s_http_payload, sizeof(s_http_payload)) == 0U)
		return 0U;
	if (strstr(s_http_payload, "\"current\":") == NULL)
		return 0U;
	if (strstr(s_http_payload, "\"temperature_2m\":") == NULL)
		return 0U;
	if (strstr(s_http_payload, "\"weather_code\":") == NULL)
		return 0U;
	if (strstr(s_http_payload, "\"daily\":") == NULL)
		return 0U;
	return 1U;
}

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

	if (s_http_job == HTTP_JOB_WEATHER || s_http_job == HTTP_JOB_AQI)
	{
		WiFiTime_HttpFailStep();
		return;
	}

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

static const HttpTimeSite_t *WiFiHttp_CurrentSite(void)
{
	if (s_http_job == HTTP_JOB_WEATHER)
		return &s_weather_site;
	if (s_http_job == HTTP_JOB_AQI)
		return &s_aqi_site;
	if (s_http_site_idx >= (uint8_t)(sizeof(s_http_sites) / sizeof(s_http_sites[0])))
		return NULL;
	return &s_http_sites[s_http_site_idx];
}

static void WiFiTime_HttpSendSiteStart(void)
{
	const HttpTimeSite_t *site;

	site = WiFiHttp_CurrentSite();
	if (site == NULL)
	{
		WiFiTime_HttpFinish(0);
		return;
	}

	snprintf(s_http_cipstart, sizeof(s_http_cipstart),
		"AT+CIPSTART=\"TCP\",\"%s\",80", site->host);
	snprintf(s_http_cipsend, sizeof(s_http_cipsend),
		"AT+CIPSEND=%u", (unsigned)site->req_len);

	ESP8266_RxFlush();
	WiFiTime_HttpAtSend(s_http_cipstart);
	s_http_step = HTTP_ST_CIPSTART;
	s_http_deadline = BSP_GetTickMs() + 20000U;
	printf("HTTP %s: %s\r\n",
		(s_http_job == HTTP_JOB_WEATHER) ? "weather" :
		(s_http_job == HTTP_JOB_AQI) ? "aqi" : "time", site->host);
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
	const char *log_snap;
	const char *tag;
	const HttpTimeSite_t *site;
	uint32_t now;

	now = BSP_GetTickMs();
	s_http_busy = 0;

	if (s_http_resp_len > 0U)
		log_snap = s_http_resp_snap;
	else
	{
		ESP8266_RxSnapshot(snap, sizeof(snap));
		log_snap = snap;
	}

	if (s_http_job == HTTP_JOB_WEATHER || s_http_job == HTTP_JOB_AQI)
	{
		if (s_http_job == HTTP_JOB_AQI)
			WiFiHttp_LogRaw("aqi", log_snap);
		else
			WiFiHttp_LogRaw("weather", log_snap);
		s_http_resp_len = 0U;

		if (ok && WiFiWeather_IsPlausible())
		{
			if (s_weather_info.aqi_valid && s_weather_info.pm25_valid)
			{
				printf("Weather Shiyan: %dC %u%% hi/lo=%d/%d feel=%d wind=%u.%u"
					" AQI=%u PM2.5=%u code=%u\r\n",
					(int)s_weather_info.temp,
					(unsigned)s_weather_info.humi,
					(int)s_weather_info.temp_max,
					(int)s_weather_info.temp_min,
					s_weather_info.apparent_valid ? (int)s_weather_info.apparent : (int)s_weather_info.temp,
					(unsigned)(s_weather_info.wind_x10 / 10U),
					(unsigned)(s_weather_info.wind_x10 % 10U),
					(unsigned)s_weather_info.aqi,
					(unsigned)s_weather_info.pm25,
					(unsigned)s_weather_info.code);
			}
			else if (s_weather_info.aqi_valid)
			{
				printf("Weather Shiyan: %dC %u%% hi/lo=%d/%d feel=%d wind=%u.%u"
					" AQI=%u code=%u\r\n",
					(int)s_weather_info.temp,
					(unsigned)s_weather_info.humi,
					(int)s_weather_info.temp_max,
					(int)s_weather_info.temp_min,
					s_weather_info.apparent_valid ? (int)s_weather_info.apparent : (int)s_weather_info.temp,
					(unsigned)(s_weather_info.wind_x10 / 10U),
					(unsigned)(s_weather_info.wind_x10 % 10U),
					(unsigned)s_weather_info.aqi,
					(unsigned)s_weather_info.code);
			}
			else
			{
				printf("Weather Shiyan: %dC %u%% hi/lo=%d/%d feel=%d wind=%u.%u code=%u\r\n",
					(int)s_weather_info.temp,
					(unsigned)s_weather_info.humi,
					(int)s_weather_info.temp_max,
					(int)s_weather_info.temp_min,
					s_weather_info.apparent_valid ? (int)s_weather_info.apparent : (int)s_weather_info.temp,
					(unsigned)(s_weather_info.wind_x10 / 10U),
					(unsigned)(s_weather_info.wind_x10 % 10U),
					(unsigned)s_weather_info.code);
			}
			if (!s_weather_info.aqi_valid && s_http_job == HTTP_JOB_AQI)
				printf("AQI fetch failed (weather kept)\r\n");
			strcpy(s_status_text, "WxOK");
		}
		else if (WiFiWeather_IsPlausible())
		{
			printf("Weather Shiyan: %dC %u%% (partial, AQI missing)\r\n",
				(int)s_weather_info.temp, (unsigned)s_weather_info.humi);
			s_weather_info.aqi_valid = 0U;
			s_weather_info.pm25_valid = 0U;
			strcpy(s_status_text, "WxOK");
		}
		else
		{
			uint16_t json_len;
			uint8_t ready;

			if (s_http_job == HTTP_JOB_WEATHER)
			{
				if (!s_weather_info.valid)
					WiFiWeather_Parse(log_snap);
				json_len = WiFiHttp_CopyPayload(log_snap, s_http_payload,
					sizeof(s_http_payload));
				ready = WiFiWeather_HttpResponseReady(log_snap);
				printf("Weather fetch failed json=%u ready=%u\r\n",
					(unsigned)json_len, (unsigned)ready);
			}
			else if (s_http_job == HTTP_JOB_AQI)
			{
				if (!s_weather_info.aqi_valid)
					WiFiAqi_Parse(log_snap);
				json_len = WiFiHttp_CopyPayload(log_snap, s_http_payload,
					sizeof(s_http_payload));
				ready = WiFiAqi_HttpResponseReady(log_snap);
				printf("AQI fetch failed json=%u ready=%u\r\n",
					(unsigned)json_len, (unsigned)ready);
			}
			else
				printf("Weather fetch failed\r\n");

			if (!WiFiWeather_IsPlausible())
				s_weather_info.valid = 0U;
			s_weather_info.aqi_valid = 0U;
			s_weather_info.pm25_valid = 0U;
			strcpy(s_status_text, "WxFail");
		}
		s_weather_next_ms = now + 1800000U;
		s_wifi_state = WIFI_STATE_READY;
		return;
	}

	site = WiFiHttp_CurrentSite();
	if (site != NULL && site->host != NULL)
	{
		snprintf(snap, sizeof(snap), "time:%s", site->host);
		tag = snap;
	}
	else
		tag = "time";

	WiFiHttp_LogRaw(tag, log_snap);
	s_http_resp_len = 0U;

	if (ok && s_beijing_time.valid && WiFiTime_IsPlausible())
	{
		WiFiTime_PrintSynced("HTTP");
		strcpy(s_status_text, "TimeOK");
	}
	else if (ok && s_beijing_time.valid)
	{
		WiFiTime_Invalidate();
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
	s_http_job = HTTP_JOB_TIME;
	s_http_step = HTTP_ST_MUX;
	s_http_site_idx = 0;
	s_http_retry = 0;
	s_http_last_rx_total = 0;
	s_http_resp_len = 0U;
	s_wifi_state = WIFI_STATE_SYNC_TIME;
	strcpy(s_status_text, "HttpTime");

	ESP8266_RxFlush();
	WiFiTime_HttpAtSend("AT+CIPMUX=0");
	s_http_deadline = BSP_GetTickMs() + 5000U;
}

static void WiFiAqi_HttpChainStart(void)
{
	s_http_busy = 1U;
	s_http_job = HTTP_JOB_AQI;
	s_http_step = HTTP_ST_MUX;
	s_http_site_idx = 0U;
	s_http_retry = 0U;
	s_http_last_rx_total = 0U;
	s_http_resp_len = 0U;
	strcpy(s_status_text, "HttpAqi");

	ESP8266_RxFlush();
	WiFiTime_HttpAtSend("AT+CIPMUX=0");
	s_http_deadline = BSP_GetTickMs() + 5000U;
}

static void WiFiWeather_HttpStart(void)
{
	if (s_http_busy)
		return;

	s_weather_info.aqi_valid = 0U;
	s_http_busy = 1;
	s_http_job = HTTP_JOB_WEATHER;
	s_http_step = HTTP_ST_MUX;
	s_http_site_idx = 0;
	s_http_retry = 0;
	s_http_last_rx_total = 0;
	s_http_resp_len = 0U;
	s_wifi_state = WIFI_STATE_SYNC_TIME;
	strcpy(s_status_text, "HttpWx");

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
			char tag[48];

			site = WiFiHttp_CurrentSite();
			ESP8266_RxSnapshot(snap, sizeof(snap));
			printf("CIPSTART fail %s\r\n", (site != NULL) ? site->host : "?");
			if (site != NULL && site->host != NULL)
				snprintf(tag, sizeof(tag), "cipstart:%s", site->host);
			else
				strcpy(tag, "cipstart");
			WiFiHttp_LogRaw(tag, snap);
			WiFiTime_HttpTryNextSite();
		}
		break;

	case HTTP_ST_CIPSEND_CMD:
		if (ESP8266_RxContains(">"))
		{
			site = WiFiHttp_CurrentSite();
			if (site == NULL)
			{
				WiFiTime_HttpFailStep();
				break;
			}
			s_http_last_rx_total = ESP8266_GetRxTotal();
			ESP8266_SendBytes((const uint8_t *)site->req, site->req_len);
			s_http_step = HTTP_ST_WAIT_RESP;
			s_http_deadline = now + ((s_http_job == HTTP_JOB_TIME) ? 15000U : 25000U);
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
			s_http_deadline = now + WiFiHttp_IdleMs(s_http_job);
		}

		ESP8266_RxSnapshot(snap, sizeof(snap));
		if (s_http_job == HTTP_JOB_WEATHER)
		{
			if (WiFiWeather_HttpResponseReady(snap))
			{
				WiFiHttp_KeepResponse(snap);
				WiFiWeather_Parse(snap);
				if (WiFiWeather_IsPlausible())
				{
					s_http_step = HTTP_ST_CLOSE;
					WiFiTime_HttpAtSend("AT+CIPCLOSE");
					s_http_deadline = now + 5000U;
					break;
				}
			}
		}
		else if (s_http_job == HTTP_JOB_AQI)
		{
			if (WiFiAqi_HttpResponseReady(snap))
			{
				WiFiHttp_KeepResponse(snap);
				WiFiAqi_Parse(snap);
				s_http_step = HTTP_ST_CLOSE;
				WiFiTime_HttpAtSend("AT+CIPCLOSE");
				s_http_deadline = now + 5000U;
				break;
			}
		}
		else if (WiFiTime_HttpResponseReady(snap))
		{
			WiFiHttp_KeepResponse(snap);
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
		{
			if (s_http_job == HTTP_JOB_AQI && WiFiAqi_HttpResponseReady(snap))
			{
				WiFiHttp_KeepResponse(snap);
				WiFiAqi_Parse(snap);
				s_http_step = HTTP_ST_CLOSE;
				WiFiTime_HttpAtSend("AT+CIPCLOSE");
				s_http_deadline = now + 5000U;
			}
			else if (s_http_job == HTTP_JOB_WEATHER && WiFiWeather_HttpResponseReady(snap))
			{
				WiFiHttp_KeepResponse(snap);
				WiFiWeather_Parse(snap);
				if (WiFiWeather_IsPlausible())
				{
					s_http_step = HTTP_ST_CLOSE;
					WiFiTime_HttpAtSend("AT+CIPCLOSE");
					s_http_deadline = now + 5000U;
				}
				else
					WiFiTime_HttpTryNextSite();
			}
			else
				WiFiTime_HttpTryNextSite();
		}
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
		{
			if (s_http_job == HTTP_JOB_WEATHER && WiFiWeather_IsPlausible())
			{
				WiFiAqi_HttpChainStart();
				break;
			}
			if (s_http_job == HTTP_JOB_AQI)
				WiFiTime_HttpFinish(WiFiWeather_IsPlausible() ? 1U : 0U);
			else if (s_http_job == HTTP_JOB_WEATHER)
				WiFiTime_HttpFinish(0U);
			else
				WiFiTime_HttpFinish(WiFiTime_IsPlausible() ? 1U : 0U);
		}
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
	memset(&s_weather_info, 0, sizeof(s_weather_info));
	strcpy(s_status_text, "Init");
	s_wifi_state = WIFI_STATE_BOOT;
	s_next_resync_ms = 0;
	s_weather_next_ms = 0;
	s_weather_pending = 0;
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

	if (s_wifi_state == WIFI_STATE_READY && AT_Engine_IsIdle() && !s_http_busy &&
		s_weather_pending)
	{
		s_weather_pending = 0U;
		WiFiWeather_HttpStart();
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
			if (s_wifi_online && !s_http_busy)
			{
				if ((int32_t)(BSP_GetTickMs() - s_weather_next_ms) >= 0)
					WiFiWeather_HttpStart();
				else
					WiFiTime_HttpStart();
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

uint8_t WiFiTime_IsValid(void)
{
	return s_beijing_time.valid;
}

const BeijingTime *WiFiTime_Get(void)
{
	return &s_beijing_time;
}

uint8_t WiFiWeather_IsValid(void)
{
	return s_weather_info.valid;
}

const WiFiWeatherInfo *WiFiWeather_Get(void)
{
	return &s_weather_info;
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
