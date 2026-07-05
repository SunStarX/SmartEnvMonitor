#include "./wifi/protocol/wifi_http.h"
#include "./wifi/service/wifi_time.h"
#include "./wifi/service/wifi_weather.h"
#include "./wifi/hal/bsp_esp8266.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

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

typedef struct
{
	const char *host;
	const char *req;
	uint16_t req_len;
} WifiHttpSite;

static const WifiHttpSite s_http_sites[] =
{
	{ "api.m.taobao.com",  HTTP_REQ_TAOBAO,     (uint16_t)(sizeof(HTTP_REQ_TAOBAO) - 1U) },
	{ "quanxi.baidu.com",  HTTP_REQ_BAIDU,      (uint16_t)(sizeof(HTTP_REQ_BAIDU) - 1U) },
	{ "www.baidu.com",     HTTP_REQ_BAIDU_ROOT, (uint16_t)(sizeof(HTTP_REQ_BAIDU_ROOT) - 1U) }
};

static const WifiHttpSite s_weather_site =
{
	"api.open-meteo.com",
	HTTP_REQ_WEATHER,
	(uint16_t)(sizeof(HTTP_REQ_WEATHER) - 1U)
};

static const WifiHttpSite s_aqi_site =
{
	"air-quality-api.open-meteo.com",
	HTTP_REQ_AQI,
	(uint16_t)(sizeof(HTTP_REQ_AQI) - 1U)
};

typedef enum
{
	WIFI_HTTP_ST_MUX = 0,
	WIFI_HTTP_ST_CIPMODE,
	WIFI_HTTP_ST_CIPSTART,
	WIFI_HTTP_ST_CIPSEND_CMD,
	WIFI_HTTP_ST_WAIT_RESP,
	WIFI_HTTP_ST_WAIT_CLOSE,
	WIFI_HTTP_ST_CLOSE
} WifiHttpStep;

#define WIFI_HTTP_LOG_CHUNK 384U

static WifiHttpFinishFn s_on_finish;
static WifiHttpStep s_http_step;
static WifiHttpJob s_http_job;
static uint8_t s_http_site_idx;
static uint8_t s_http_retry;
static uint8_t s_http_busy;
static uint32_t s_http_deadline;
static uint32_t s_http_last_rx_total;
static char s_http_cipstart[80];
static char s_http_cipsend[24];
static char s_http_resp_snap[ESP8266_RX_BUF_SIZE];
static char s_http_stream[ESP8266_RX_BUF_SIZE];
static char s_http_payload[WIFI_HTTP_PAYLOAD_BUF];
static uint16_t s_http_resp_len;

static void WifiHttp_Finish(uint8_t ok);
static void WifiHttp_AtSend(const char *cmd);
static void WifiHttp_SendSiteStart(void);
static void WifiHttp_FailStep(void);
static void WifiHttp_TryNextSite(void);
static const WifiHttpSite *WifiHttp_CurrentSite(void);
static void WifiHttp_LogSection(const char *title, const char *data);
static const char *WifiHttp_IpdPayload(const char *ipd);
static uint16_t WifiHttp_CleanStream(const char *snap, char *out, uint16_t out_sz);
static uint8_t WifiHttp_IsChunked(const char *stream);
static uint16_t WifiHttp_DecodeChunked(const char *body, const char *stream_end,
	char *out, uint16_t out_sz);
static uint32_t WifiHttp_IdleMs(WifiHttpJob job);

void WifiHttp_Init(WifiHttpFinishFn on_finish)
{
	s_on_finish = on_finish;
	s_http_busy = 0U;
	s_http_resp_len = 0U;
}

uint8_t WifiHttp_IsBusy(void)
{
	return s_http_busy;
}

WifiHttpJob WifiHttp_GetJob(void)
{
	return s_http_job;
}

uint8_t WifiHttp_GetSiteIndex(void)
{
	return s_http_site_idx;
}

const char *WifiHttp_GetSavedResponse(void)
{
	return s_http_resp_snap;
}

void WifiHttp_KeepResponse(const char *snap)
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

static void WifiHttp_LogSection(const char *title, const char *data)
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

void WifiHttp_LogRaw(const char *tag, const char *snap)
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

	WifiHttp_LogSection("RAW", snap);

	if (WifiHttp_CleanStream(snap, s_http_stream, sizeof(s_http_stream)) > 0U)
		WifiHttp_LogSection("STREAM", s_http_stream);

	if (WifiHttp_CopyPayload(snap, s_http_payload, sizeof(s_http_payload)) > 0U)
		WifiHttp_LogSection("JSON", s_http_payload);

	printf("======== HTTP %s RX end ========\r\n", tag);
}

static const char *WifiHttp_IpdPayload(const char *ipd)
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

static uint16_t WifiHttp_CleanStream(const char *snap, char *out, uint16_t out_sz)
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

		payload = WifiHttp_IpdPayload(ipd);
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

static uint8_t WifiHttp_IsChunked(const char *stream)
{
	if (stream == NULL)
		return 0U;
	return (strstr(stream, "Transfer-Encoding: chunked") != NULL) ? 1U : 0U;
}

static uint16_t WifiHttp_DecodeChunked(const char *body, const char *stream_end,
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

uint16_t WifiHttp_CopyPayload(const char *snap, char *out, uint16_t out_sz)
{
	const char *body;
	const char *stream_end;
	uint16_t slen;

	if (snap == NULL || out == NULL || out_sz < 2U)
		return 0U;

	out[0] = '\0';
	slen = WifiHttp_CleanStream(snap, s_http_stream, sizeof(s_http_stream));
	if (slen == 0U)
		return 0U;

	stream_end = s_http_stream + slen;
	body = strstr(s_http_stream, "\r\n\r\n");
	if (body == NULL)
		return 0U;
	body += 4;

	if (WifiHttp_IsChunked(s_http_stream))
		return WifiHttp_DecodeChunked(body, stream_end, out, out_sz);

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

static uint32_t WifiHttp_IdleMs(WifiHttpJob job)
{
	if (job == WIFI_HTTP_JOB_TIME)
		return 3000U;
	if (job == WIFI_HTTP_JOB_AQI)
		return 12000U;
	return 8000U;
}

static void WifiHttp_TryNextSite(void)
{
	uint8_t site_count;

	if (s_http_job == WIFI_HTTP_JOB_WEATHER || s_http_job == WIFI_HTTP_JOB_AQI)
	{
		WifiHttp_FailStep();
		return;
	}

	site_count = (uint8_t)(sizeof(s_http_sites) / sizeof(s_http_sites[0]));
	if (s_http_site_idx + 1U < site_count)
	{
		s_http_site_idx++;
		ESP8266_RxFlush();
		WifiHttp_AtSend("AT+CIPCLOSE");
		s_http_step = WIFI_HTTP_ST_WAIT_CLOSE;
		s_http_deadline = BSP_GetTickMs() + 4000U;
	}
	else
	{
		WifiHttp_FailStep();
	}
}

static void WifiHttp_AtSend(const char *cmd)
{
	ESP8266_SendString(cmd);
	ESP8266_SendString("\r\n");
}

static const WifiHttpSite *WifiHttp_CurrentSite(void)
{
	if (s_http_job == WIFI_HTTP_JOB_WEATHER)
		return &s_weather_site;
	if (s_http_job == WIFI_HTTP_JOB_AQI)
		return &s_aqi_site;
	if (s_http_site_idx >= (uint8_t)(sizeof(s_http_sites) / sizeof(s_http_sites[0])))
		return NULL;
	return &s_http_sites[s_http_site_idx];
}

static void WifiHttp_SendSiteStart(void)
{
	const WifiHttpSite *site;

	site = WifiHttp_CurrentSite();
	if (site == NULL)
	{
		WifiHttp_Finish(0U);
		return;
	}

	snprintf(s_http_cipstart, sizeof(s_http_cipstart),
		"AT+CIPSTART=\"TCP\",\"%s\",80", site->host);
	snprintf(s_http_cipsend, sizeof(s_http_cipsend),
		"AT+CIPSEND=%u", (unsigned)site->req_len);

	ESP8266_RxFlush();
	WifiHttp_AtSend(s_http_cipstart);
	s_http_step = WIFI_HTTP_ST_CIPSTART;
	s_http_deadline = BSP_GetTickMs() + 20000U;
	printf("HTTP %s: %s\r\n",
		(s_http_job == WIFI_HTTP_JOB_WEATHER) ? "weather" :
		(s_http_job == WIFI_HTTP_JOB_AQI) ? "aqi" : "time", site->host);
}

static void WifiHttp_Finish(uint8_t ok)
{
	char snap[ESP8266_RX_BUF_SIZE];
	const char *log_snap;
	WifiHttpJob job;

	job = s_http_job;
	s_http_busy = 0U;

	if (s_http_resp_len > 0U)
		log_snap = s_http_resp_snap;
	else
	{
		ESP8266_RxSnapshot(snap, sizeof(snap));
		log_snap = snap;
	}

	if (s_on_finish != NULL)
		s_on_finish(ok, job, log_snap);

	s_http_resp_len = 0U;
}

static void WifiHttp_FailStep(void)
{
	if (s_http_retry < 1U)
	{
		s_http_retry++;
		s_http_site_idx = 0U;
		ESP8266_RxFlush();
		WifiHttp_AtSend("AT+CIPCLOSE");
		s_http_step = WIFI_HTTP_ST_WAIT_CLOSE;
		s_http_deadline = BSP_GetTickMs() + 4000U;
		return;
	}
	WifiHttp_Finish(0U);
}

void WifiHttp_StartTime(void)
{
	if (s_http_busy)
		return;

	WiFiTime_ModuleInvalidate();
	s_http_busy = 1U;
	s_http_job = WIFI_HTTP_JOB_TIME;
	s_http_step = WIFI_HTTP_ST_MUX;
	s_http_site_idx = 0U;
	s_http_retry = 0U;
	s_http_last_rx_total = 0U;
	s_http_resp_len = 0U;

	ESP8266_RxFlush();
	WifiHttp_AtSend("AT+CIPMUX=0");
	s_http_deadline = BSP_GetTickMs() + 5000U;
}

void WifiHttp_StartAqiChain(void)
{
	s_http_busy = 1U;
	s_http_job = WIFI_HTTP_JOB_AQI;
	s_http_step = WIFI_HTTP_ST_MUX;
	s_http_site_idx = 0U;
	s_http_retry = 0U;
	s_http_last_rx_total = 0U;
	s_http_resp_len = 0U;

	ESP8266_RxFlush();
	WifiHttp_AtSend("AT+CIPMUX=0");
	s_http_deadline = BSP_GetTickMs() + 5000U;
}

void WifiHttp_StartWeather(void)
{
	if (s_http_busy)
		return;

	WiFiWeather_ModuleClearAqi();
	s_http_busy = 1U;
	s_http_job = WIFI_HTTP_JOB_WEATHER;
	s_http_step = WIFI_HTTP_ST_MUX;
	s_http_site_idx = 0U;
	s_http_retry = 0U;
	s_http_last_rx_total = 0U;
	s_http_resp_len = 0U;

	ESP8266_RxFlush();
	WifiHttp_AtSend("AT+CIPMUX=0");
	s_http_deadline = BSP_GetTickMs() + 5000U;
}

void WifiHttp_Process(void)
{
	const WifiHttpSite *site;
	char snap[ESP8266_RX_BUF_SIZE];
	uint32_t now;

	if (!s_http_busy)
		return;

	now = BSP_GetTickMs();
	if ((int32_t)(now - s_http_deadline) >= 0)
	{
		WifiHttp_FailStep();
		return;
	}

	switch (s_http_step)
	{
	case WIFI_HTTP_ST_MUX:
		if (ESP8266_RxContains("OK") ||
		    ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			ESP8266_RxFlush();
			WifiHttp_AtSend("AT+CIPMODE=0");
			s_http_step = WIFI_HTTP_ST_CIPMODE;
			s_http_deadline = now + 5000U;
		}
		break;

	case WIFI_HTTP_ST_CIPMODE:
		if (ESP8266_RxContains("OK") ||
		    ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
			WifiHttp_SendSiteStart();
		break;

	case WIFI_HTTP_ST_CIPSTART:
		if (ESP8266_RxContains("CONNECT") || ESP8266_RxContains(",CONNECT"))
		{
			ESP8266_RxFlush();
			WifiHttp_AtSend(s_http_cipsend);
			s_http_step = WIFI_HTTP_ST_CIPSEND_CMD;
			s_http_deadline = now + 8000U;
		}
		else if (ESP8266_RxContains("ALREADY CONNECT"))
		{
			WifiHttp_AtSend("AT+CIPCLOSE");
			s_http_deadline = now + 3000U;
		}
		else if (ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			char tag[48];

			site = WifiHttp_CurrentSite();
			ESP8266_RxSnapshot(snap, sizeof(snap));
			printf("CIPSTART fail %s\r\n", (site != NULL) ? site->host : "?");
			if (site != NULL && site->host != NULL)
				snprintf(tag, sizeof(tag), "cipstart:%s", site->host);
			else
				strcpy(tag, "cipstart");
			WifiHttp_LogRaw(tag, snap);
			WifiHttp_TryNextSite();
		}
		break;

	case WIFI_HTTP_ST_CIPSEND_CMD:
		if (ESP8266_RxContains(">"))
		{
			site = WifiHttp_CurrentSite();
			if (site == NULL)
			{
				WifiHttp_FailStep();
				break;
			}
			s_http_last_rx_total = ESP8266_GetRxTotal();
			ESP8266_SendBytes((const uint8_t *)site->req, site->req_len);
			s_http_step = WIFI_HTTP_ST_WAIT_RESP;
			s_http_deadline = now + ((s_http_job == WIFI_HTTP_JOB_TIME) ? 15000U : 25000U);
		}
		else if (ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			WifiHttp_FailStep();
		}
		break;

	case WIFI_HTTP_ST_WAIT_RESP:
	{
		uint32_t rx_total = ESP8266_GetRxTotal();

		if (rx_total != s_http_last_rx_total)
		{
			s_http_last_rx_total = rx_total;
			s_http_deadline = now + WifiHttp_IdleMs(s_http_job);
		}

		ESP8266_RxSnapshot(snap, sizeof(snap));
		if (s_http_job == WIFI_HTTP_JOB_WEATHER)
		{
			if (WiFiWeather_HttpResponseReady(snap))
			{
				WifiHttp_KeepResponse(snap);
				WiFiWeather_Parse(snap);
				if (WiFiWeather_IsPlausible())
				{
					s_http_step = WIFI_HTTP_ST_CLOSE;
					WifiHttp_AtSend("AT+CIPCLOSE");
					s_http_deadline = now + 5000U;
					break;
				}
			}
		}
		else if (s_http_job == WIFI_HTTP_JOB_AQI)
		{
			if (WiFiAqi_HttpResponseReady(snap))
			{
				WifiHttp_KeepResponse(snap);
				WiFiAqi_Parse(snap);
				s_http_step = WIFI_HTTP_ST_CLOSE;
				WifiHttp_AtSend("AT+CIPCLOSE");
				s_http_deadline = now + 5000U;
				break;
			}
		}
		else if (WiFiTime_HttpResponseReady(snap))
		{
			WifiHttp_KeepResponse(snap);
			WiFiTime_TryParseHttp(snap);
			if (WiFiTime_IsPlausible())
			{
				s_http_step = WIFI_HTTP_ST_CLOSE;
				WifiHttp_AtSend("AT+CIPCLOSE");
				s_http_deadline = now + 5000U;
				break;
			}
		}
		if (ESP8266_RxContains("CLOSED"))
		{
			if (s_http_job == WIFI_HTTP_JOB_AQI && WiFiAqi_HttpResponseReady(snap))
			{
				WifiHttp_KeepResponse(snap);
				WiFiAqi_Parse(snap);
				s_http_step = WIFI_HTTP_ST_CLOSE;
				WifiHttp_AtSend("AT+CIPCLOSE");
				s_http_deadline = now + 5000U;
			}
			else if (s_http_job == WIFI_HTTP_JOB_WEATHER && WiFiWeather_HttpResponseReady(snap))
			{
				WifiHttp_KeepResponse(snap);
				WiFiWeather_Parse(snap);
				if (WiFiWeather_IsPlausible())
				{
					s_http_step = WIFI_HTTP_ST_CLOSE;
					WifiHttp_AtSend("AT+CIPCLOSE");
					s_http_deadline = now + 5000U;
				}
				else
					WifiHttp_TryNextSite();
			}
			else
				WifiHttp_TryNextSite();
		}
		break;
	}

	case WIFI_HTTP_ST_WAIT_CLOSE:
		if (ESP8266_RxContains("OK") || ESP8266_RxContains("CLOSED") ||
		    ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			if (s_http_retry > 0U && s_http_site_idx == 0U)
			{
				s_http_step = WIFI_HTTP_ST_MUX;
				ESP8266_RxFlush();
				WifiHttp_AtSend("AT+CIPMUX=0");
				s_http_deadline = now + 5000U;
			}
			else
			{
				WifiHttp_SendSiteStart();
			}
		}
		break;

	case WIFI_HTTP_ST_CLOSE:
		if (ESP8266_RxContains("OK") || ESP8266_RxContains("CLOSED") ||
		    ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		{
			if (s_http_job == WIFI_HTTP_JOB_WEATHER && WiFiWeather_IsPlausible())
			{
				WifiHttp_StartAqiChain();
				break;
			}
			if (s_http_job == WIFI_HTTP_JOB_AQI)
				WifiHttp_Finish(WiFiWeather_IsPlausible() ? 1U : 0U);
			else if (s_http_job == WIFI_HTTP_JOB_WEATHER)
				WifiHttp_Finish(0U);
			else
				WifiHttp_Finish(WiFiTime_IsPlausible() ? 1U : 0U);
		}
		break;

	default:
		break;
	}
}
