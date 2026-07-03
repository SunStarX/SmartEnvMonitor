#include "./wifi/at_engine.h"
#include "./wifi/bsp_esp8266.h"
#include <stdio.h>
#include <string.h>

#define AT_RESPONSE_SIZE   512

static AtEngineState s_state = AT_STATE_IDLE;
static AtEngineResult s_result = AT_ENGINE_IDLE;
static const AtCmdStep *s_steps;
static uint8_t s_step_count;
static uint8_t s_step_index;
static uint8_t s_retry_count;
static uint8_t s_extend_count;
static uint32_t s_deadline_ms;
static AtEngineDoneFn s_done_fn;
static AtEngineResult s_last_result = AT_ENGINE_IDLE;
static char s_response[AT_RESPONSE_SIZE];

static uint8_t AT_Engine_ResponseHasError(void)
{
	if (ESP8266_RxContains("ERROR") || ESP8266_RxContains("FAIL"))
		return 1;
	if (ESP8266_RxContains("+CWJAP:1") || ESP8266_RxContains("+CWJAP:2") ||
	    ESP8266_RxContains("+CWJAP:3") || ESP8266_RxContains("+CWJAP:4"))
		return 1;
	return 0;
}

static uint8_t AT_Engine_IsWifiConnecting(void)
{
	if (ESP8266_RxContains("WIFI GOT IP"))
		return 0;
	if (ESP8266_RxContains("WIFI CONNECTED"))
		return 1;
	return 0;
}

static uint8_t AT_Engine_ResponseMatched(const AtCmdStep *step)
{
	if (step->expect != NULL && ESP8266_RxContains(step->expect))
		return 1;
	if (step->alt_expect != NULL && ESP8266_RxContains(step->alt_expect))
		return 1;
	if (step->expect == NULL && step->alt_expect == NULL && ESP8266_RxContains("OK"))
		return 1;
	return 0;
}

static void AT_Engine_Finish(AtEngineResult result)
{
	s_result = result;
	s_last_result = result;
	s_state = AT_STATE_IDLE;
	s_steps = NULL;
	s_step_count = 0;
	s_step_index = 0;
	s_retry_count = 0;
	s_extend_count = 0;
	if (s_done_fn != NULL)
	{
		AtEngineDoneFn fn = s_done_fn;
		s_done_fn = NULL;
		fn(result);
	}
}

static void AT_Engine_SendCurrentStep(void)
{
	const AtCmdStep *step;

	if (s_steps == NULL || s_step_index >= s_step_count)
	{
		AT_Engine_Finish(AT_ENGINE_OK);
		return;
	}

	step = &s_steps[s_step_index];
	if (s_retry_count == 0U)
		s_extend_count = 0U;
	ESP8266_RxFlush();
	memset(s_response, 0, sizeof(s_response));
	ESP8266_SendString(step->cmd);
	ESP8266_SendString("\r\n");
	s_deadline_ms = BSP_GetTickMs() + step->timeout_ms;
	s_state = AT_STATE_WAITING;
}

void AT_Engine_Init(void)
{
	s_state = AT_STATE_IDLE;
	s_result = AT_ENGINE_IDLE;
	s_steps = NULL;
	s_step_count = 0;
	s_step_index = 0;
	s_retry_count = 0;
	s_extend_count = 0;
	s_done_fn = NULL;
	memset(s_response, 0, sizeof(s_response));
}

void AT_Engine_Abort(void)
{
	s_done_fn = NULL;
	s_steps = NULL;
	s_state = AT_STATE_IDLE;
	s_result = AT_ENGINE_IDLE;
}

uint8_t AT_Engine_IsIdle(void)
{
	return (s_state == AT_STATE_IDLE);
}

AtEngineState AT_Engine_GetState(void)
{
	return s_state;
}

const char *AT_Engine_GetResponse(void)
{
	ESP8266_RxSnapshot(s_response, AT_RESPONSE_SIZE);
	return s_response;
}

uint8_t AT_Engine_IsBusy(void)
{
	return (s_state == AT_STATE_WAITING);
}

uint8_t AT_Engine_GetStepIndex(void)
{
	return s_step_index;
}

uint8_t AT_Engine_GetStepCount(void)
{
	return s_step_count;
}

const char *AT_Engine_GetCurrentCmd(void)
{
	if (s_steps != NULL && s_step_index < s_step_count)
		return s_steps[s_step_index].cmd;
	return "";
}

AtEngineResult AT_Engine_GetLastResult(void)
{
	return s_last_result;
}

void AT_Engine_RunScript(const AtCmdStep *steps, uint8_t step_count, AtEngineDoneFn done_fn)
{
	if (steps == NULL || step_count == 0U)
		return;

	s_steps = steps;
	s_step_count = step_count;
	s_step_index = 0;
	s_retry_count = 0;
	s_extend_count = 0;
	s_done_fn = done_fn;
	s_result = AT_ENGINE_BUSY;
	AT_Engine_SendCurrentStep();
}

void AT_Engine_Process(void)
{
	const AtCmdStep *step;
	uint32_t now;

	if (s_state != AT_STATE_WAITING || s_steps == NULL)
		return;

	step = &s_steps[s_step_index];
	now = BSP_GetTickMs();

	ESP8266_RxSnapshot(s_response, AT_RESPONSE_SIZE);

	if (AT_Engine_ResponseMatched(step))
	{
		s_step_index++;
		s_retry_count = 0;
		if (s_step_index >= s_step_count)
			AT_Engine_Finish(AT_ENGINE_OK);
		else
			AT_Engine_SendCurrentStep();
		return;
	}

	if (AT_Engine_ResponseHasError())
	{
		if (s_retry_count < step->retry_max)
		{
			s_retry_count++;
			AT_Engine_SendCurrentStep();
		}
		else
		{
			printf("AT error: %s\r\n", step->cmd);
			printf("RX: %.120s\r\n", s_response);
			AT_Engine_Finish(AT_ENGINE_ERROR);
		}
		return;
	}

	if ((int32_t)(now - s_deadline_ms) >= 0)
	{
		/* ?????? AP ?? DHCP ?????????????????? flush ????? CWJAP ??????? */
		if (AT_Engine_IsWifiConnecting() && s_extend_count < 2U)
		{
			s_extend_count++;
			s_deadline_ms = now + 30000U;
			return;
		}

		if (s_retry_count < step->retry_max)
		{
			s_retry_count++;
			AT_Engine_SendCurrentStep();
		}
		else
		{
			printf("AT timeout: %s\r\n", step->cmd);
			printf("RX: %.120s\r\n", s_response);
			AT_Engine_Finish(AT_ENGINE_TIMEOUT);
		}
	}
}
