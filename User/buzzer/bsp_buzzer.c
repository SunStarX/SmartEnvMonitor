/**
 * @brief  无源蜂鸣器驱动 (PB13 / TIM1_CH1N PWM)
 *
 * 发声原理:
 *   无源蜂鸣器没有内置振荡电路, 需要外部给它特定频率的方波, 它会随频率振动发声。
 *   不同频率对应不同音高 (如 262Hz=Do, 392Hz=Sol), 控制每个音持续多久就是节奏。
 *
 * 硬件映射:
 *   PB13 默认复用为 TIM1 通道 1 互补输出 (TIM1_CH1N), 用 PWM 在引脚上产生方波。
 *
 * 频率换算 (初始化后由 Buzzer_SetFreq 动态改 ARR):
 *   TIM1 挂在 APB2, 系统 72MHz 时计数时钟 = 72M / (PSC+1)
 *   本驱动令 PSC+1 = 72, 得到 1MHz 计数时钟 (每 1us 计 1 次)
 *   PWM 频率 f = 1MHz / (ARR+1)
 *   例: 要 262Hz (Do) -> ARR+1 = 1000000/262 ≈ 3817
 *   CCR1 = (ARR+1)/2 -> 50% 占空比方波, 无源蜂鸣器响度较好
 */

#include "./buzzer/bsp_buzzer.h"
#include "./core/systick/bsp_SysTick.h"

#define BUZZER_GPIO_PORT    GPIOB
#define BUZZER_GPIO_CLK     RCC_APB2Periph_GPIOB
#define BUZZER_GPIO_PIN     GPIO_Pin_13
#define BUZZER_TIM_CLK      RCC_APB2Periph_TIM1
#define BUZZER_TIM          TIM1
#define BUZZER_TIM_CLK_HZ   1000000UL   /* 预分频后定时器计数频率: 1MHz */

/* 单音符: 频率(Hz) + 持续时间(ms) */
typedef struct
{
	uint16_t freq_hz;
	uint16_t duration_ms;
} BuzzerNote;

/**
 * @brief  运行时修改 PWM 输出频率 (不重新初始化, 只写 ARR/CCR1 及开关位)
 * @param  freq_hz  目标频率, 0 表示关闭输出
 *
 * 公式: period = 1MHz / freq_hz
 *       ARR = period - 1
 *       CCR1 = period / 2  (高电平占一半, 方波)
 */
static void Buzzer_SetFreq(uint16_t freq_hz)
{
	uint32_t period;

	if (freq_hz == 0)
	{
		/* TIM1->CCR1 = 0: 比较值归零, OC1REF 恒为无效, PB13 无有效 PWM 波形 */
		BUZZER_TIM->CCR1 = 0;
		/* TIM1->BDTR MOE=0: 高级定时器主输出关闭, CH1N 引脚停止驱动 (须先关 MOE 再停计数) */
		TIM_CtrlPWMOutputs(BUZZER_TIM, DISABLE);
		/* TIM1->CR1 CEN=0: 停止计数器, CNT 不再递增 */
		TIM_Cmd(BUZZER_TIM, DISABLE);
		return;
	}

	period = BUZZER_TIM_CLK_HZ / freq_hz;
	if (period < 2)
		period = 2;

	/*
	 * TIM1->ARR: 自动重装载值, PWM 周期 = (ARR+1) × 计数时钟周期
	 *   例 262Hz -> period=3817 -> ARR=3816 -> f = 1MHz/3817 ≈ 262Hz
	 *   已开 ARPE, 新 ARR 在下次更新事件(计数到顶)时生效, 改频不断波
	 */
	BUZZER_TIM->ARR = (uint16_t)(period - 1);
	/*
	 * TIM1->CCR1: 通道 1 比较值, PWM1 模式下 CNT<CCR1 时 OC1REF 有效
	 *   取 period/2 -> 50% 占空比方波, 无源蜂鸣器响度较好
	 */
	BUZZER_TIM->CCR1 = (uint16_t)(period / 2);
	/* TIM1->CR1 CEN=1: 启动计数器, CNT 从 0 向上计数到 ARR 后归零循环 */
	TIM_Cmd(BUZZER_TIM, ENABLE);
	/* TIM1->BDTR MOE=1: 使能主输出, CH1N(PB13) 才真正输出 PWM (高级定时器必须) */
	TIM_CtrlPWMOutputs(BUZZER_TIM, ENABLE);
}

/**
 * @brief  定时器 + PWM 一次性初始化
 *
 * 寄存器映射总览 (TIM1):
 *   RCC_APB2ENR -> GPIOB/TIM1/AFIO 时钟
 *   GPIOB_CRH   -> PB13 复用推挽
 *   CR1         -> 计数模式/时钟分频/ARR 预装载/计数使能 CEN
 *   PSC         -> 预分频, 72MHz -> 1MHz 计数时钟
 *   ARR         -> PWM 周期 (运行时由 Buzzer_SetFreq 改写)
 *   RCR         -> 重复计数 (本驱动不用)
 *   CCMR1       -> OC1 模式 PWM1、CCR1 预装载 OC1PE
 *   CCER        -> CH1/CH1N 使能与极性
 *   CCR1        -> 比较值, 决定占空比
 *   CR2         -> 空闲态 OIS1/OIS1N
 *   BDTR        -> MOE 主输出使能 (高级定时器特有)
 */
void Buzzer_Init(void)
{
	GPIO_InitTypeDef gpio;
	TIM_TimeBaseInitTypeDef tim_base;
	TIM_OCInitTypeDef tim_oc;

	/*
	 * RCC->APB2ENR 置位:
	 *   IOPBEN (bit2)  -> GPIOB 时钟, 否则无法配置 PB13
	 *   TIM1EN (bit11) -> TIM1 时钟, 否则定时器寄存器不可写
	 *   AFIOEN (bit0)  -> AFIO 时钟 (部分重映射场景需要, 本板 PB13 为默认 TIM1_CH1N)
	 */
	RCC_APB2PeriphClockCmd(BUZZER_GPIO_CLK | BUZZER_TIM_CLK | RCC_APB2Periph_AFIO, ENABLE);

	/*
	 * GPIOB->CRH 配置 PB13 (CRH 管 Pin8~15, 每 pin 占 4bit: MODE[1:0]+CNF[1:0])
	 *   MODE = 11 -> 输出最大 50MHz
	 *   CNF  = 10 -> 复用推挽输出 (AF_PP), 引脚由 TIM1 硬件接管, 非软件 GPIO 翻转
	 * 硬件连接: PB13 = TIM1_CH1N (通道 1 互补输出)
	 */
	gpio.GPIO_Pin = BUZZER_GPIO_PIN;
	gpio.GPIO_Mode = GPIO_Mode_AF_PP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(BUZZER_GPIO_PORT, &gpio);

	/* TIM_DeInit: 将 TIM1 各寄存器恢复默认, 避免上次运行残留配置 */
	TIM_DeInit(BUZZER_TIM);

	/* ---------- 时基单元 TIM_TimeBaseInit -> 写入 CR1 / PSC / ARR / RCR / EGR ---------- */

	/*
	 * TIM1->PSC (预分频寄存器)
	 *   计数时钟 f_cnt = f_TIM1 / (PSC+1)
	 *   系统 72MHz, PSC=71 -> f_cnt = 72M/72 = 1MHz (每计 1 次 = 1us)
	 *   1MHz 便于口算: ARR+1 = 1000000/freq_hz
	 */
	tim_base.TIM_Prescaler = (uint16_t)(SystemCoreClock / BUZZER_TIM_CLK_HZ - 1);

	/*
	 * TIM1->CR1 CMS+DIR (计数模式)
	 *   TIM_CounterMode_Up -> CMS=00, DIR=0: 仅向上计数, CNT 0->ARR->0 循环
	 *   边沿对齐 PWM 的标准配置
	 */
	tim_base.TIM_CounterMode = TIM_CounterMode_Up;

	/*
	 * TIM1->ARR (自动重装载寄存器)
	 *   初值 999 仅占位 (对应约 1kHz), 播放音符时 Buzzer_SetFreq 会重写
	 *   PWM 频率 f = f_cnt / (ARR+1)
	 */
	tim_base.TIM_Period = 999;

	/*
	 * TIM1->CR1 CKD[1:0] (时钟分频, 给数字滤波/死区用)
	 *   TIM_CKD_DIV1 -> CKD=00: 不分频, 与 f_cnt 一致; 本驱动无滤波/死区需求
	 */
	tim_base.TIM_ClockDivision = TIM_CKD_DIV1;

	/*
	 * TIM1->RCR (重复计数寄存器, 仅高级定时器)
	 *   RCR=0: 每 (ARR+1) 次计数产生 1 次更新事件; 不影响 PWM 周期计算
	 *   (若 RCR=N, 则 (N+1) 个 PWM 周期才更新一次 ARR/CCR 缓冲)
	 */
	tim_base.TIM_RepetitionCounter = 0;

	/* 内部还会写 TIM1->EGR UG=1, 强制装载 PSC/RCR 到影子寄存器, 使分频立即生效 */
	TIM_TimeBaseInit(BUZZER_TIM, &tim_base);

	/* ---------- 输出比较 TIM_OC1Init -> 写入 CCMR1 / CCER / CCR1 / CR2 ---------- */

	/*
	 * TIM1->CCMR1 OC1M[2:0] (输出比较 1 模式)
	 *   TIM_OCMode_PWM1 -> OC1M=110 (PWM 模式 1):
	 *     向上计数时 CNT < CCR1 -> OC1REF 有效(高); CNT >= CCR1 -> 无效(低)
	 *   CC1S=00: 通道 1 配置为输出, 非输入捕获
	 */
	tim_oc.TIM_OCMode = TIM_OCMode_PWM1;

	/*
	 * TIM1->CCER CC1E (通道 1 主输出使能)
	 *   Disable: PA8/TIM1_CH1 不输出 (本板蜂鸣器接 CH1N/PB13, 主通道不用)
	 */
	tim_oc.TIM_OutputState = TIM_OutputState_Disable;

	/*
	 * TIM1->CCER CC1NE (通道 1 互补输出使能)
	 *   Enable: PB13/TIM1_CH1N 输出 OC1REF 经极性/死区后的波形
	 */
	tim_oc.TIM_OutputNState = TIM_OutputNState_Enable;

	/*
	 * TIM1->CCR1 (捕获/比较寄存器 1)
	 *   初值 500: 占位 50% 占空比 (ARR=999 时), 实际播放由 Buzzer_SetFreq 改写
	 */
	tim_oc.TIM_Pulse = 500;

	/*
	 * TIM1->CCER CC1P (通道 1 极性)
	 *   TIM_OCPolarity_High -> CC1P=0: OC1REF 高有效时输出高 (主通道虽关闭, 极性仍写入)
	 */
	tim_oc.TIM_OCPolarity = TIM_OCPolarity_High;

	/*
	 * TIM1->CCER CC1NP (通道 1 互补极性)
	 *   TIM_OCNPolarity_High -> CC1NP=0: 不反相, CH1N 与 OC1REF 同相
	 */
	tim_oc.TIM_OCNPolarity = TIM_OCNPolarity_High;

	/*
	 * TIM1->CR2 OIS1 (主通道空闲态)
	 *   TIM_OCIdleState_Reset -> MOE=0 或刹车时 CH1 输出低
	 */
	tim_oc.TIM_OCIdleState = TIM_OCIdleState_Reset;

	/*
	 * TIM1->CR2 OIS1N (互补通道空闲态)
	 *   TIM_OCNIdleState_Reset -> 关闭主输出时 PB13 空闲为低
	 */
	tim_oc.TIM_OCNIdleState = TIM_OCNIdleState_Reset;

	TIM_OC1Init(BUZZER_TIM, &tim_oc);

	/*
	 * TIM1->CCMR1 OC1PE=1 (CCR1 预装载)
	 *   新 CCR1 在更新事件时从缓冲装入, 改占空比/频率时波形不 glitch
	 */
	TIM_OC1PreloadConfig(BUZZER_TIM, TIM_OCPreload_Enable);

	/*
	 * TIM1->CR1 ARPE=1 (ARR 预装载)
	 *   新 ARR 在更新事件时装载, Buzzer_SetFreq 改音高时计数连续
	 */
	TIM_ARRPreloadConfig(BUZZER_TIM, ENABLE);

	/* 初始关闭: CCR1=0, MOE=0, CEN=0 */
	Buzzer_Stop();
}

void Buzzer_Stop(void)
{
	Buzzer_SetFreq(0);
}

/**
 * @brief  播放一个音
 * @note   流程: 设频率(PWM方波) -> 延时 duration_ms -> 关断 -> 短休止 30ms 区分音符
 */
void Buzzer_PlayNote(uint16_t freq_hz, uint16_t duration_ms)
{
	Buzzer_SetFreq(freq_hz);
	Delay_ms(duration_ms);
	Buzzer_Stop();
	Delay_ms(30);
}

/*
 * 《小星星》曲谱 (C 大调)
 * 每行 {频率Hz, 时长ms}:
 *   262=Do(C4) 294=Re 330=Mi 349=Fa 392=Sol 440=La
 * 按顺序逐个 Buzzer_PlayNote, 频率决定音高, 时长决定节奏
 */
static const BuzzerNote s_twinkle[] =
{
	{262, 500}, {262, 500}, {392, 500}, {392, 500}, {440, 500}, {440, 500}, {392, 1000},
	{349, 500}, {349, 500}, {330, 500}, {330, 500}, {294, 500}, {294, 500}, {262, 1000},
	{392, 500}, {392, 500}, {349, 500}, {349, 500}, {330, 500}, {330, 500}, {294, 1000},
	{392, 500}, {392, 500}, {349, 500}, {349, 500}, {330, 500}, {330, 500}, {294, 1000},
	{262, 500}, {262, 500}, {392, 500}, {392, 500}, {440, 500}, {440, 500}, {392, 1000},
	{349, 500}, {349, 500}, {330, 500}, {330, 500}, {294, 500}, {294, 500}, {262, 1000},
};

/** @brief  遍历曲谱数组, 把每个元素转成一次“音高+时长”, 串联成整首曲子 */
void Buzzer_PlayTwinkle(void)
{
	uint16_t i;

	for (i = 0; i < sizeof(s_twinkle) / sizeof(s_twinkle[0]); i++)
	{
		if (s_twinkle[i].freq_hz == 0)
			Delay_ms(s_twinkle[i].duration_ms); /* 休止符: 只等待不发声 */
		else
			Buzzer_PlayNote(s_twinkle[i].freq_hz, s_twinkle[i].duration_ms);
	}
}
