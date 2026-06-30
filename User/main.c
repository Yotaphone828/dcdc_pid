#include "stm32f10x.h"                  // Device header
#include "oled.h"
#include "INA226.h"
#include "stdio.h"

#define KEY_DEBOUNCE_TICKS        2
#define SET_VOLT_MIN_DV           17
#define SET_VOLT_MAX_DV           74
#define SET_VOLT_DEFAULT_DV       33

#define PWM_PERIOD_COUNTS         960
#define PWM_MIN_COMPARE           0
#define PWM_MAX_COMPARE           (PWM_PERIOD_COUNTS - 1)

#define FB_VOUT_ZERO_CV           734
#define FB_VDAC_GAIN_PER_1000     1696
#define MCU_VDAC_FULL_CV          330

#define CONTROL_DEADBAND_CV       1
#define CONTROL_UPDATE_DIVIDER    3
#define CONTROL_FINE_STEP_COUNTS  1
#define CONTROL_COARSE_STEP_COUNTS 3
#define CONTROL_COARSE_ERROR_CV   30

typedef enum
{
	PAGE_MAIN = 0,
	PAGE_SET
} PageState;

typedef struct
{
	u8 lastRaw;
	u8 stable;
	u8 count;
} KeyFilter;

static PageState g_page = PAGE_MAIN;
static u8 g_pidEnabled = 0;
static u8 g_voltageConfirmed = 0;
static s16 g_setVoltageDv = SET_VOLT_DEFAULT_DV;
static s32 g_pwmCompare = 0;
static u8 g_controlTick = 0;

static KeyFilter g_keyPa0 = {0, 0, 0};
static KeyFilter g_keyPa8 = {0, 0, 0};
static KeyFilter g_keyPa11 = {0, 0, 0};

static void Control_GPIO_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO, ENABLE);

	GPIO_ResetBits(GPIOA, GPIO_Pin_3);
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_3;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_8 | GPIO_Pin_11;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOA, &GPIO_InitStructure);
}

static void PWM_TIM3_CH1_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	TIM_TimeBaseStructure.TIM_Period = PWM_PERIOD_COUNTS - 1;
	TIM_TimeBaseStructure.TIM_Prescaler = 0;
	TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = 0;
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
	TIM_OC1Init(TIM3, &TIM_OCInitStructure);

	TIM_OC1PreloadConfig(TIM3, TIM_OCPreload_Enable);
	TIM_ARRPreloadConfig(TIM3, ENABLE);
	TIM_Cmd(TIM3, ENABLE);
}

static void Vin_ADC_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	ADC_InitTypeDef ADC_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_ADC1, ENABLE);
	RCC_ADCCLKConfig(RCC_PCLK2_Div6);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AIN;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	ADC_InitStructure.ADC_Mode = ADC_Mode_Independent;
	ADC_InitStructure.ADC_ScanConvMode = DISABLE;
	ADC_InitStructure.ADC_ContinuousConvMode = DISABLE;
	ADC_InitStructure.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
	ADC_InitStructure.ADC_DataAlign = ADC_DataAlign_Right;
	ADC_InitStructure.ADC_NbrOfChannel = 1;
	ADC_Init(ADC1, &ADC_InitStructure);

	ADC_Cmd(ADC1, ENABLE);
	ADC_ResetCalibration(ADC1);
	while(ADC_GetResetCalibrationStatus(ADC1) == SET)
	{
	}
	ADC_StartCalibration(ADC1);
	while(ADC_GetCalibrationStatus(ADC1) == SET)
	{
	}
}

static u16 Vin_ADC_Read(void)
{
	ADC_RegularChannelConfig(ADC1, ADC_Channel_2, 1, ADC_SampleTime_55Cycles5);
	ADC_SoftwareStartConvCmd(ADC1, ENABLE);
	while(ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC) == RESET)
	{
	}
	return ADC_GetConversionValue(ADC1);
}

static u8 Key_Update(KeyFilter *key, u8 rawPressed)
{
	if (rawPressed == key->lastRaw)
	{
		if (key->count < KEY_DEBOUNCE_TICKS)
		{
			key->count++;
		}
	}
	else
	{
		key->lastRaw = rawPressed;
		key->count = 0;
	}

	if ((key->count >= KEY_DEBOUNCE_TICKS) && (key->stable != rawPressed))
	{
		key->stable = rawPressed;
		if (key->stable != 0)
		{
			return 1;
		}
	}

	return 0;
}

static u8 Key_Pressed(GPIO_TypeDef *port, u16 pin, KeyFilter *key)
{
	u8 rawPressed;

	rawPressed = (GPIO_ReadInputDataBit(port, pin) == Bit_RESET) ? 1 : 0;
	return Key_Update(key, rawPressed);
}

static void PA3_Toggle(void)
{
	GPIO_WriteBit(GPIOA, GPIO_Pin_3, (BitAction)(1 - GPIO_ReadOutputDataBit(GPIOA, GPIO_Pin_3)));
}

static u8 Output_IsEnabled(void)
{
	return GPIO_ReadOutputDataBit(GPIOA, GPIO_Pin_3);
}

static u32 Vin_To_CentiVolt(u16 adcValue)
{
	return ((u32)adcValue * 110 + 227) / 455;
}

static u32 Vout_To_CentiVolt(u16 inaValue)
{
	return ((u32)inaValue * 100 + 400) / 800;
}

static u32 Iout_To_10000Amp(u16 inaValue)
{
	return ((u32)inaValue * 10000 + 2000) / 4000;
}

static u32 Pout_To_MilliWatt(u16 inaValue)
{
	return ((u32)inaValue * 25 + 5) / 10;
}

static void PWM_SetCompare(s32 compare)
{
	if (compare < PWM_MIN_COMPARE)
	{
		compare = PWM_MIN_COMPARE;
	}
	else if (compare > PWM_MAX_COMPARE)
	{
		compare = PWM_MAX_COMPARE;
	}

	g_pwmCompare = compare;
	TIM_SetCompare1(TIM3, (u16)g_pwmCompare);
}

static s32 VoltageControl_TargetToCompare(void)
{
	s32 targetCv;
	s32 vdacCv;

	targetCv = (s32)g_setVoltageDv * 10;
	vdacCv = ((s32)FB_VOUT_ZERO_CV - targetCv) * 1000 / FB_VDAC_GAIN_PER_1000;

	if (vdacCv < 0)
	{
		vdacCv = 0;
	}
	else if (vdacCv > MCU_VDAC_FULL_CV)
	{
		vdacCv = MCU_VDAC_FULL_CV;
	}

	return vdacCv * PWM_MAX_COMPARE / MCU_VDAC_FULL_CV;
}

static void VoltageControl_Reset(void)
{
	g_controlTick = 0;
	PWM_SetCompare(VoltageControl_TargetToCompare());
}

static void VoltageControl_Stop(void)
{
	g_controlTick = 0;
	g_pidEnabled = 0;
	PWM_SetCompare(0);
}

static void VoltageControl_StartIfReady(void)
{
	if ((g_voltageConfirmed != 0) && (Output_IsEnabled() != 0))
	{
		VoltageControl_Reset();
		g_pidEnabled = 1;
	}
	else
	{
		VoltageControl_Stop();
	}
}

static void VoltageControl_Update(u32 voutCv)
{
	s32 targetCv;
	s32 errorCv;
	s32 step;

	g_controlTick++;
	if (g_controlTick < CONTROL_UPDATE_DIVIDER)
	{
		return;
	}
	g_controlTick = 0;

	targetCv = (s32)g_setVoltageDv * 10;
	errorCv = targetCv - (s32)voutCv;

	if ((errorCv <= CONTROL_DEADBAND_CV) && (errorCv >= -CONTROL_DEADBAND_CV))
	{
		return;
	}

	if ((errorCv > CONTROL_COARSE_ERROR_CV) || (errorCv < -CONTROL_COARSE_ERROR_CV))
	{
		step = CONTROL_COARSE_STEP_COUNTS;
	}
	else
	{
		step = CONTROL_FINE_STEP_COUNTS;
	}

	if (errorCv > 0)
	{
		PWM_SetCompare(g_pwmCompare - step);
	}
	else
	{
		PWM_SetCompare(g_pwmCompare + step);
	}
}

static void Display_ClearLine(u8 y)
{
	OLED_ShowString(0, y, (u8 *)"                     ", 8, 1);
}

static void Display_MainPage(u32 vinCv, u32 voutCv, u32 iout10000A, u32 poutMw)
{
	char showData[20];

	sprintf(showData, "Vin:%lu.%02luV", (unsigned long)(vinCv / 100), (unsigned long)(vinCv % 100));
	Display_ClearLine(0);
	OLED_ShowString(0, 0, (u8 *)showData, 8, 1);

	sprintf(showData, "Vout:%lu.%02luV", (unsigned long)(voutCv / 100), (unsigned long)(voutCv % 100));
	Display_ClearLine(8);
	OLED_ShowString(0, 8, (u8 *)showData, 8, 1);

	sprintf(showData, "Iout:%lu.%04luA", (unsigned long)(iout10000A / 10000), (unsigned long)(iout10000A % 10000));
	Display_ClearLine(16);
	OLED_ShowString(0, 16, (u8 *)showData, 8, 1);

	sprintf(showData, "Pout:%lu.%03luW", (unsigned long)(poutMw / 1000), (unsigned long)(poutMw % 1000));
	Display_ClearLine(24);
	OLED_ShowString(0, 24, (u8 *)showData, 8, 1);

	OLED_Refresh();
}

static void Display_SetPage(void)
{
	char showData[20];

	Display_ClearLine(0);
	OLED_ShowString(0, 0, (u8 *)"Set Vout", 8, 1);

	sprintf(showData, "Set:%d.%dV", g_setVoltageDv / 10, g_setVoltageDv % 10);
	Display_ClearLine(8);
	OLED_ShowString(0, 8, (u8 *)showData, 8, 1);

	Display_ClearLine(16);
	OLED_ShowString(0, 16, (u8 *)"PA8:- PA11:+", 8, 1);

	Display_ClearLine(24);
	OLED_ShowString(0, 24, (u8 *)"PA0:OK", 8, 1);

	OLED_Refresh();
}

int main(void)
{
	u16 adcValue;
	u16 inaValue;
	u32 vinCv;
	u32 voutCv;
	u32 iout10000A;
	u32 poutMw;
	u8 keyPa0;
	u8 keyPa8;
	u8 keyPa11;

	Control_GPIO_Init();
	PWM_TIM3_CH1_Init();
	Vin_ADC_Init();
	OLED_Init();
	INA226_Init();
	OLED_Clear();
	
	while (1)
	{
		keyPa0 = Key_Pressed(GPIOA, GPIO_Pin_0, &g_keyPa0);
		keyPa8 = Key_Pressed(GPIOA, GPIO_Pin_8, &g_keyPa8);
		keyPa11 = Key_Pressed(GPIOA, GPIO_Pin_11, &g_keyPa11);

		if (g_page == PAGE_SET)
		{
			if ((keyPa8 != 0) && (g_setVoltageDv > SET_VOLT_MIN_DV))
			{
				g_setVoltageDv--;
			}

			if ((keyPa11 != 0) && (g_setVoltageDv < SET_VOLT_MAX_DV))
			{
				g_setVoltageDv++;
			}

			if (keyPa0 != 0)
			{
				g_voltageConfirmed = 1;
				g_page = PAGE_MAIN;
				VoltageControl_StartIfReady();
				OLED_Clear();
			}
			else
			{
				Display_SetPage();
			}
		}
		else
		{
			if (keyPa0 != 0)
			{
				PA3_Toggle();
				VoltageControl_StartIfReady();
			}

			if (keyPa11 != 0)
			{
				VoltageControl_Stop();
				g_page = PAGE_SET;
				OLED_Clear();
				Display_SetPage();
			}
			else
			{
				adcValue = Vin_ADC_Read();
				vinCv = Vin_To_CentiVolt(adcValue);

				inaValue = INA226_GetVoltage(WRITE_ADDR);
				voutCv = Vout_To_CentiVolt(inaValue);

				inaValue = INA226_GetShuntCurrent(WRITE_ADDR);
				iout10000A = Iout_To_10000Amp(inaValue);

				inaValue = INA226_Get_Power(WRITE_ADDR);
				poutMw = Pout_To_MilliWatt(inaValue);

				if (g_pidEnabled != 0)
				{
					VoltageControl_Update(voutCv);
				}

				Display_MainPage(vinCv, voutCv, iout10000A, poutMw);
			}
		}
	}
}
