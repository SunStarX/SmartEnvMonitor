/**
 * @brief  HTTP 对时与北京时区本地时钟
 */
#include "./wifi/wifi_types.h"
#include "./wifi/service/wifi_time.h"
#include "./wifi/hal/bsp_esp8266.h"
#include "./wifi/protocol/wifi_http.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static BeijingTime s_beijing_time;
static uint32_t s_last_second_ms;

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
	if (sscanf(p, "Date: %*3s, %d %3s %d %d:%d:%d",
		&day, mon, &year, &hour, &minute, &second) != 6)
		return;
	mon_num = WiFiTime_ParseMonth(mon);
	if (mon_num == 0U)
		return;
	WiFiTime_ApplyUnixUtc(WiFiTime_GmtToUnix((uint16_t)year, mon_num, (uint8_t)day,
		(uint8_t)hour, (uint8_t)minute, (uint8_t)second));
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

void WiFiTime_ModuleReset(void)
{
	memset(&s_beijing_time, 0, sizeof(s_beijing_time));
	s_last_second_ms = 0;
}

void WiFiTime_ModuleInvalidate(void)
{
	s_beijing_time.valid = 0;
}

uint8_t WiFiTime_IsPlausible(void)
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

uint8_t WiFiTime_HttpResponseReady(const char *snap)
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

void WiFiTime_TryParseHttp(const char *response)
{
	WiFiTime_ModuleInvalidate();

	if (strstr(response, "Date: ") != NULL)
	{
		WiFiTime_ParseHttpDate(response);
		if (WiFiTime_IsPlausible())
			return;
		WiFiTime_ModuleInvalidate();
	}

	if (strstr(response, "\"t\":") != NULL)
	{
		WiFiTime_ParseTaobao(response);
		if (WiFiTime_IsPlausible())
			return;
		WiFiTime_ModuleInvalidate();
	}

	if (strstr(response, "datetime\":\"") != NULL)
	{
		WiFiTime_ParseWorldTimeApi(response);
		if (WiFiTime_IsPlausible())
			return;
		WiFiTime_ModuleInvalidate();
	}

	if (strstr(response, "sysTime2") != NULL || strstr(response, "<html") == NULL)
	{
		WiFiTime_ParsePlainMs(response);
		if (WiFiTime_IsPlausible())
			return;
		WiFiTime_ModuleInvalidate();
	}
}

void WiFiTime_PrintSynced(const char *via)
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
