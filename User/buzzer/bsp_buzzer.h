#ifndef __BSP_BUZZER_H
#define __BSP_BUZZER_H

#include "stm32f10x.h"

void Buzzer_Init(void);                                      /* TIM1 PWM 初始化 (PB13) */
void Buzzer_PlayNote(uint16_t freq_hz, uint16_t duration_ms); /* 单音: 频率 + 时长 */
void Buzzer_Stop(void);                                      /* 关闭 PWM 输出 */
void Buzzer_PlayTwinkle(void);                               /* 播放《小星星》 */

#endif
