#ifndef __DHT11_H
#define __DHT11_H

#include "stm32f10x.h"

typedef struct
{
	uint8_t humi_int;
	uint8_t humi_deci;
	uint8_t temp_int;
	uint8_t temp_deci;
	uint8_t check_sum;
} DHT11_Data_TypeDef;

/* DHT11 数据脚 PD2 (PA5 已用于 SPI1_SCK) */
#define DHT11_Dout_SCK_APBxClock_FUN   RCC_APB2PeriphClockCmd
#define DHT11_Dout_GPIO_CLK            RCC_APB2Periph_GPIOD
#define DHT11_Dout_GPIO_PORT           GPIOD
#define DHT11_Dout_GPIO_PIN            GPIO_Pin_2

#define DHT11_Dout_0                   GPIO_ResetBits(DHT11_Dout_GPIO_PORT, DHT11_Dout_GPIO_PIN)
#define DHT11_Dout_1                   GPIO_SetBits(DHT11_Dout_GPIO_PORT, DHT11_Dout_GPIO_PIN)
#define DHT11_Dout_IN()                GPIO_ReadInputDataBit(DHT11_Dout_GPIO_PORT, DHT11_Dout_GPIO_PIN)

void DHT11_Init(void);
uint8_t DHT11_Read_TempAndHumidity(DHT11_Data_TypeDef *DHT11_Data);

#endif
