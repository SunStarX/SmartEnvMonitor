/**
 * @brief  Open-Meteo 天气与 AQI 解析
 */
#include "./wifi/wifi_types.h"
#include "./wifi/service/wifi_weather.h"
#include "./wifi/protocol/wifi_http.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static WiFiWeatherInfo s_weather_info;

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

void WiFiWeather_ModuleReset(void)
{
	memset(&s_weather_info, 0, sizeof(s_weather_info));
}

void WiFiWeather_ModuleClearAqi(void)
{
	s_weather_info.aqi_valid = 0U;
	s_weather_info.pm25_valid = 0U;
}

uint8_t WiFiWeather_IsPlausible(void)
{
	if (!s_weather_info.valid)
		return 0U;
	if (s_weather_info.temp < -20 || s_weather_info.temp > 55)
		return 0U;
	if (s_weather_info.humi > 100U)
		return 0U;
	return 1U;
}

void WiFiWeather_Parse(const char *response)
{
	const char *cur;
	const char *p;
	char payload[WIFI_HTTP_PAYLOAD_BUF];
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

	if (WifiHttp_CopyPayload(response, payload, sizeof(payload)) == 0U)
	{
		printf("Parse wx: payload empty\r\n");
		return;
	}

	cur = strstr(payload, "\"current\":");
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

	WiFiWeather_ParseDaily(payload);
	WiFiWeather_LogParsed();
}

void WiFiAqi_Parse(const char *response)
{
	const char *cur;
	const char *p;
	char payload[WIFI_HTTP_PAYLOAD_BUF];
	int aqi;
	float pm25_f;

	s_weather_info.aqi_valid = 0U;
	s_weather_info.pm25_valid = 0U;

	if (WifiHttp_CopyPayload(response, payload, sizeof(payload)) == 0U)
	{
		printf("Parse aqi: payload empty\r\n");
		return;
	}

	cur = strstr(payload, "\"current\":");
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

uint8_t WiFiAqi_HttpResponseReady(const char *snap)
{
	char payload[WIFI_HTTP_PAYLOAD_BUF];

	if (WifiHttp_CopyPayload(snap, payload, sizeof(payload)) == 0U)
		return 0U;
	if (strstr(payload, "\"current\":") == NULL)
		return 0U;
	if (strstr(payload, "\"us_aqi\":") == NULL)
		return 0U;
	if (strstr(payload, "\"pm2_5\":") == NULL)
		return 0U;
	return 1U;
}

uint8_t WiFiWeather_HttpResponseReady(const char *snap)
{
	char payload[WIFI_HTTP_PAYLOAD_BUF];

	if (WifiHttp_CopyPayload(snap, payload, sizeof(payload)) == 0U)
		return 0U;
	if (strstr(payload, "\"current\":") == NULL)
		return 0U;
	if (strstr(payload, "\"temperature_2m\":") == NULL)
		return 0U;
	if (strstr(payload, "\"weather_code\":") == NULL)
		return 0U;
	if (strstr(payload, "\"daily\":") == NULL)
		return 0U;
	return 1U;
}

void WiFiWeather_LogSummary(void)
{
	if (!WiFiWeather_IsPlausible())
		return;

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
}

uint8_t WiFiWeather_IsValid(void)
{
	return s_weather_info.valid;
}

const WiFiWeatherInfo *WiFiWeather_Get(void)
{
	return &s_weather_info;
}

WiFiWeatherInfo *WiFiWeather_ModuleMut(void)
{
	return &s_weather_info;
}
