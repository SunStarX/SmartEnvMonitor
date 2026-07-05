#include "./wifi/hal/bsp_esp8266.h"
#include "misc.h"
#include <string.h>

static volatile uint32_t s_ms_tick;

static uint8_t s_rx_buf[ESP8266_RX_BUF_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static volatile uint32_t s_rx_total;

void BSP_TickInit(void)
{
	TIM_TimeBaseInitTypeDef tim;
	NVIC_InitTypeDef nvic;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);

	tim.TIM_Prescaler = 7200 - 1;
	tim.TIM_Period = 10 - 1;
	tim.TIM_ClockDivision = TIM_CKD_DIV1;
	tim.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInit(TIM3, &tim);
	TIM_ClearFlag(TIM3, TIM_FLAG_Update);
	TIM_ITConfig(TIM3, TIM_IT_Update, ENABLE);
	TIM_Cmd(TIM3, ENABLE);

	nvic.NVIC_IRQChannel = TIM3_IRQn;
	nvic.NVIC_IRQChannelPreemptionPriority = 2;
	nvic.NVIC_IRQChannelSubPriority = 0;
	nvic.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&nvic);
}

uint32_t BSP_GetTickMs(void)
{
	return s_ms_tick;
}

void TIM3_IRQHandler(void)
{
	if (TIM_GetITStatus(TIM3, TIM_IT_Update) != RESET)
	{
		TIM_ClearITPendingBit(TIM3, TIM_IT_Update);
		s_ms_tick++;
	}
}

static void ESP8266_GPIO_Init(void)
{
	GPIO_InitTypeDef gpio;

	RCC_APB2PeriphClockCmd(ESP8266_GPIO_CLK, ENABLE);

	gpio.GPIO_Pin = ESP8266_CHPD_PIN | ESP8266_RST_PIN;
	gpio.GPIO_Mode = GPIO_Mode_Out_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(ESP8266_CHPD_PORT, &gpio);

	GPIO_SetBits(ESP8266_CHPD_PORT, ESP8266_CHPD_PIN);
	GPIO_SetBits(ESP8266_RST_PORT, ESP8266_RST_PIN);
}

static void ESP8266_USART_Init(void)
{
	GPIO_InitTypeDef gpio;
	USART_InitTypeDef usart;
	NVIC_InitTypeDef nvic;

	ESP8266_USART_APBxClkCmd(ESP8266_USART_CLK, ENABLE);
	RCC_APB2PeriphClockCmd(ESP8266_GPIO_CLK, ENABLE);

	gpio.GPIO_Pin = ESP8266_USART_TX_PIN;
	gpio.GPIO_Mode = GPIO_Mode_AF_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(ESP8266_USART_TX_PORT, &gpio);

	gpio.GPIO_Pin = ESP8266_USART_RX_PIN;
	gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(ESP8266_USART_RX_PORT, &gpio);

	usart.USART_BaudRate = 115200;
	usart.USART_WordLength = USART_WordLength_8b;
	usart.USART_StopBits = USART_StopBits_1;
	usart.USART_Parity = USART_Parity_No;
	usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	usart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(ESP8266_USARTx, &usart);

	nvic.NVIC_IRQChannel = ESP8266_USART_IRQn;
	nvic.NVIC_IRQChannelPreemptionPriority = 1;
	nvic.NVIC_IRQChannelSubPriority = 0;
	nvic.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&nvic);

	USART_ITConfig(ESP8266_USARTx, USART_IT_RXNE, ENABLE);
	USART_Cmd(ESP8266_USARTx, ENABLE);
}

void ESP8266_RxFlush(void)
{
	s_rx_head = 0;
	s_rx_tail = 0;
}

uint32_t ESP8266_GetRxTotal(void)
{
	return s_rx_total;
}

uint16_t ESP8266_GetRxPending(void)
{
	if (s_rx_head >= s_rx_tail)
		return (uint16_t)(s_rx_head - s_rx_tail);
	return (uint16_t)(ESP8266_RX_BUF_SIZE - s_rx_tail + s_rx_head);
}

static void ESP8266_RxPush(uint8_t byte)
{
	uint16_t next = (uint16_t)((s_rx_head + 1U) % ESP8266_RX_BUF_SIZE);

	if (next != s_rx_tail)
	{
		s_rx_buf[s_rx_head] = byte;
		s_rx_head = next;
		s_rx_total++;
	}
}

void ESP8266_USART_IRQHandler(void)
{
	if (USART_GetITStatus(ESP8266_USARTx, USART_IT_RXNE) != RESET)
	{
		ESP8266_RxPush((uint8_t)USART_ReceiveData(ESP8266_USARTx));
	}
}

void ESP8266_Init(void)
{
	BSP_TickInit();
	ESP8266_GPIO_Init();
	ESP8266_USART_Init();
	ESP8266_RxFlush();
}

void ESP8266_HardwareReset(void)
{
	GPIO_ResetBits(ESP8266_RST_PORT, ESP8266_RST_PIN);
	{
		volatile uint32_t i;
		for (i = 0; i < 200000U; i++) { ; }
	}
	GPIO_SetBits(ESP8266_RST_PORT, ESP8266_RST_PIN);
}

void ESP8266_SendBytes(const uint8_t *data, uint16_t len)
{
	uint16_t i;

	for (i = 0; i < len; i++)
	{
		USART_SendData(ESP8266_USARTx, data[i]);
		while (USART_GetFlagStatus(ESP8266_USARTx, USART_FLAG_TXE) == RESET) { ; }
	}
	while (USART_GetFlagStatus(ESP8266_USARTx, USART_FLAG_TC) == RESET) { ; }
}

void ESP8266_SendString(const char *str)
{
	ESP8266_SendBytes((const uint8_t *)str, (uint16_t)strlen(str));
}

uint16_t ESP8266_RxSnapshot(char *dst, uint16_t maxLen)
{
	uint16_t count = 0;
	uint16_t idx = s_rx_tail;

	while (idx != s_rx_head && count + 1U < maxLen)
	{
		dst[count++] = (char)s_rx_buf[idx];
		idx = (uint16_t)((idx + 1U) % ESP8266_RX_BUF_SIZE);
	}
	dst[count] = '\0';
	return count;
}

uint16_t ESP8266_RxCopy(char *dst, uint16_t maxLen)
{
	uint16_t count = 0;

	while (s_rx_tail != s_rx_head && count + 1U < maxLen)
	{
		dst[count++] = (char)s_rx_buf[s_rx_tail];
		s_rx_tail = (uint16_t)((s_rx_tail + 1U) % ESP8266_RX_BUF_SIZE);
	}
	dst[count] = '\0';
	return count;
}

uint8_t ESP8266_RxContains(const char *needle)
{
	char snapshot[ESP8266_RX_BUF_SIZE];
	uint16_t len;
	uint16_t i;
	uint16_t start;
	uint16_t needle_len;

	if (needle == NULL)
		return 0;

	needle_len = (uint16_t)strlen(needle);
	if (needle_len == 0U)
		return 1;

	len = ESP8266_RxSnapshot(snapshot, ESP8266_RX_BUF_SIZE);
	if (len < needle_len)
		return 0;

	start = 0;
	while (start + needle_len <= len)
	{
		for (i = 0; i < needle_len; i++)
		{
			if (snapshot[start + i] != needle[i])
				break;
		}
		if (i == needle_len)
			return 1;
		start++;
	}
	return 0;
}
