#ifndef __BSP_ESP8266_H
#define __BSP_ESP8266_H

#include "stm32f10x.h"

/* ???????? ESP8266: USART3 PB10/PB11, CH_PD PB8, RST PB9 */
#define ESP8266_USARTx              USART3
#define ESP8266_USART_CLK           RCC_APB1Periph_USART3
#define ESP8266_USART_APBxClkCmd    RCC_APB1PeriphClockCmd
#define ESP8266_USART_IRQn          USART3_IRQn
#define ESP8266_USART_IRQHandler    USART3_IRQHandler

#define ESP8266_USART_TX_PORT       GPIOB
#define ESP8266_USART_TX_PIN        GPIO_Pin_10
#define ESP8266_USART_RX_PORT       GPIOB
#define ESP8266_USART_RX_PIN        GPIO_Pin_11
#define ESP8266_GPIO_CLK            RCC_APB2Periph_GPIOB

#define ESP8266_CHPD_PORT           GPIOB
#define ESP8266_CHPD_PIN            GPIO_Pin_8
#define ESP8266_RST_PORT            GPIOB
#define ESP8266_RST_PIN             GPIO_Pin_9

#define ESP8266_RX_BUF_SIZE         2048

void BSP_TickInit(void);
uint32_t BSP_GetTickMs(void);

void ESP8266_Init(void);
void ESP8266_HardwareReset(void);
void ESP8266_SendString(const char *str);
void ESP8266_SendBytes(const uint8_t *data, uint16_t len);
void ESP8266_RxFlush(void);
uint16_t ESP8266_RxSnapshot(char *dst, uint16_t maxLen);
uint16_t ESP8266_RxCopy(char *dst, uint16_t maxLen);
uint8_t ESP8266_RxContains(const char *needle);
uint32_t ESP8266_GetRxTotal(void);
uint16_t ESP8266_GetRxPending(void);

#endif /* __BSP_ESP8266_H */
