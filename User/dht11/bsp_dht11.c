#include "./dht11/bsp_dht11.h"
#include "./core/systick/bsp_SysTick.h"

static void DHT11_GPIO_Config(void);
static void DHT11_Mode_IPU(void);
static void DHT11_Mode_Out_PP(void);
static uint8_t DHT11_ReadByte(void);

void DHT11_Init(void)
{
	DHT11_GPIO_Config();
	DHT11_Dout_1;
}

static void DHT11_GPIO_Config(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	DHT11_Dout_SCK_APBxClock_FUN(DHT11_Dout_GPIO_CLK, ENABLE);
	GPIO_InitStructure.GPIO_Pin = DHT11_Dout_GPIO_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(DHT11_Dout_GPIO_PORT, &GPIO_InitStructure);
}

static void DHT11_Mode_IPU(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	GPIO_InitStructure.GPIO_Pin = DHT11_Dout_GPIO_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(DHT11_Dout_GPIO_PORT, &GPIO_InitStructure);
}

static void DHT11_Mode_Out_PP(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	GPIO_InitStructure.GPIO_Pin = DHT11_Dout_GPIO_PIN;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(DHT11_Dout_GPIO_PORT, &GPIO_InitStructure);
}

static uint8_t DHT11_ReadByte(void)
{
	uint8_t i, temp = 0;

	for (i = 0; i < 8; i++)
	{
		while (DHT11_Dout_IN() == Bit_RESET);

		Delay_us(40);

		if (DHT11_Dout_IN() == Bit_SET)
		{
			while (DHT11_Dout_IN() == Bit_SET);
			temp |= (uint8_t)(0x01 << (7 - i));
		}
		else
		{
			temp &= (uint8_t)~(0x01 << (7 - i));
		}
	}

	return temp;
}

uint8_t DHT11_Read_TempAndHumidity(DHT11_Data_TypeDef *DHT11_Data)
{
	DHT11_Mode_Out_PP();
	DHT11_Dout_0;
	Delay_ms(18);
	DHT11_Dout_1;
	Delay_us(30);
	DHT11_Mode_IPU();

	if (DHT11_Dout_IN() == Bit_RESET)
	{
		while (DHT11_Dout_IN() == Bit_RESET);
		while (DHT11_Dout_IN() == Bit_SET);

		DHT11_Data->humi_int = DHT11_ReadByte();
		DHT11_Data->humi_deci = DHT11_ReadByte();
		DHT11_Data->temp_int = DHT11_ReadByte();
		DHT11_Data->temp_deci = DHT11_ReadByte();
		DHT11_Data->check_sum = DHT11_ReadByte();

		DHT11_Mode_Out_PP();
		DHT11_Dout_1;

		if (DHT11_Data->check_sum == DHT11_Data->humi_int + DHT11_Data->humi_deci +
		    DHT11_Data->temp_int + DHT11_Data->temp_deci)
			return SUCCESS;
		else
			return ERROR;
	}

	return ERROR;
}
