#ifndef __AT_ENGINE_H
#define __AT_ENGINE_H

#include "stm32f10x.h"

typedef enum
{
	AT_ENGINE_IDLE = 0,
	AT_ENGINE_BUSY,
	AT_ENGINE_OK,
	AT_ENGINE_ERROR,
	AT_ENGINE_TIMEOUT
} AtEngineResult;

typedef enum
{
	AT_STATE_IDLE = 0,
	AT_STATE_WAITING
} AtEngineState;

typedef void (*AtEngineDoneFn)(AtEngineResult result);

typedef struct
{
	const char *cmd;
	const char *expect;
	const char *alt_expect;
	uint32_t timeout_ms;
	uint8_t retry_max;
} AtCmdStep;

void AT_Engine_Init(void);
void AT_Engine_Process(void);
AtEngineState AT_Engine_GetState(void);
uint8_t AT_Engine_IsIdle(void);
void AT_Engine_RunScript(const AtCmdStep *steps, uint8_t step_count, AtEngineDoneFn done_fn);
void AT_Engine_Abort(void);
const char *AT_Engine_GetResponse(void);
uint8_t AT_Engine_IsBusy(void);
uint8_t AT_Engine_GetStepIndex(void);
uint8_t AT_Engine_GetStepCount(void);
const char *AT_Engine_GetCurrentCmd(void);
AtEngineResult AT_Engine_GetLastResult(void);

#endif /* __AT_ENGINE_H */
