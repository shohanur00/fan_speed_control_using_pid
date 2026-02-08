#include  "stm32g030xx.h"
#include  "gpio.h"
#include <stdio.h>
#include <string.h>
#include "IIrlpf.h"
#include "Timebase.h"

#define tx_buffer_size	128

volatile uint16_t adc_value[2] = {0},adc_buff = 0, adc_index = 0;
volatile uint8_t uart_tx_buff[tx_buffer_size];

uint8_t uart_tx_busy = 0;

void delay_ms(uint32_t ms)
{
    SysTick->LOAD = 64000 - 1;   // 64MHz ? 1ms
    SysTick->VAL  = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |
                    SysTick_CTRL_ENABLE_Msk;

    for(uint32_t i = 0; i < ms; i++)
    {
        while(!(SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk));
    }
}


void RCC_Clock_Config(void){
		//Clock Config
		RCC->CR &= ~RCC_CR_PLLON;
		while(RCC->CR & RCC_CR_PLLRDY);
		RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLSRC;   // Clear both PLLSRC bits
		RCC->PLLCFGR |=  RCC_PLLCFGR_PLLSRC_1; // 10b ? HSI16
		RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLM;
		RCC->PLLCFGR |= RCC_PLLCFGR_PLLM_0;
		RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLN;
		RCC->PLLCFGR |= (16U << RCC_PLLCFGR_PLLN_Pos);
		RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLR;
		RCC->PLLCFGR |= (1U << RCC_PLLCFGR_PLLR_Pos);
		RCC->CR |= RCC_CR_PLLON;
		while(!(RCC->CR & RCC_CR_PLLRDY)); 
		RCC->PLLCFGR |= RCC_PLLCFGR_PLLREN;
		
		FLASH->ACR &= ~FLASH_ACR_LATENCY;
		FLASH->ACR |= FLASH_ACR_LATENCY_2;  // 48–64 MHz ? 2 WS

		
		RCC->CFGR &= ~RCC_CFGR_SW;
		RCC->CFGR |= (2 << RCC_CFGR_SW_Pos);
		while (((RCC->CFGR >> RCC_CFGR_SWS_Pos) & 0x3) != 0x2);
}


void UART2_Init(void){
		RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
		GPIO_Init(GPIOA,2,GPIO_MODE_AF,GPIO_OTYPE_PP,GPIO_NOPULL,GPIO_SPEED_HIGH);
		GPIOA->AFR[0] &= ~GPIO_AFRL_AFSEL2_Msk;
		GPIOA->AFR[0] |= (1U << GPIO_AFRL_AFSEL2_Pos);
		RCC->APBENR1 |= RCC_APBENR1_USART2EN;
		USART2->CR1 = 0;
		USART2->BRR = 1667; // 38400 baud @ 64MHz
		USART2->CR1 |= USART_CR1_UE;
		USART2->CR1 |= USART_CR1_TE;
		//USART2->CR3 |= USART_CR3_DMAT;
		
}

void UART2_Send_Byte(uint8_t c){
		while(!(USART2->ISR & USART_ISR_TXE_TXFNF));
    USART2->TDR = c;
		while(!(USART2->ISR & USART_ISR_TC)); // wait transmission complete
}

void UART2_Send_Number(int32_t num)
{
    char buf[12];   // enough for -2147483648
    int i = 0;

    if(num == 0){
        UART2_Send_Byte('0');
        return;
    }

    if(num < 0){
        UART2_Send_Byte('-');
        num = -num;
    }

    while(num > 0){
        buf[i++] = (num % 10) + '0';
        num /= 10;
    }

    while(i--){
        UART2_Send_Byte(buf[i]);
    }
}

void ADC_Init(void){
	RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
	GPIO_Init(GPIOA,10,GPIO_MODE_ANALOG,GPIO_OTYPE_PP,GPIO_NOPULL,GPIO_SPEED_LOW); //ADC Channel 16
	RCC->IOPENR |= RCC_IOPENR_GPIOBEN;
	GPIO_Init(GPIOB,7,GPIO_MODE_ANALOG,GPIO_OTYPE_PP,GPIO_NOPULL,GPIO_SPEED_LOW);  //ADC Channel 11
	RCC->APBENR2 |= RCC_APBENR2_ADCEN;
	
	ADC1->CR &= ~ADC_CR_ADEN;
	while(ADC1->CR & ADC_CR_ADEN);
	
	ADC1->CR |= ADC_CR_ADVREGEN;
	for(volatile int i=0;i<30000;i++);
	ADC1->CR |= ADC_CR_ADCAL;
	while(ADC1->CR & ADC_CR_ADCAL);
	
	ADC1->CFGR1 = 0;
	ADC1->CFGR1 |= ADC_CFGR1_CONT;

	ADC1->CFGR1 |= ADC_CFGR1_DMAEN;
	ADC1->CFGR1 |= ADC_CFGR1_DMACFG;
	//ADC1->CFGR1 |= ADC_CFGR1_CHSELRMOD;
	ADC1->CFGR1 |= ADC_CFGR1_OVRMOD; // overwrite old data
	ADC1->SMPR &= ~ ADC_SMPR_SMP1_Msk;
	ADC1->SMPR |= (7U << ADC_SMPR_SMP1_Pos);
	//ADC->CCR &= ~ADC_CCR_TSEN;   // ?? this is the missing piece

	
	
	/*ADC1->IER |= ADC_IER_EOCIE;
	NVIC_SetPriority(ADC1_IRQn, 0);
	NVIC_EnableIRQ(ADC1_IRQn);
	__enable_irq();*/
	
	
	//ADC1->CHSELR = 0;
	ADC1->CHSELR = ADC_CHSELR_CHSEL11 | ADC_CHSELR_CHSEL16;
	//ADC1->CHSELR |= ADC_CHSELR_CHSEL16;


	ADC1->CR |= ADC_CR_ADEN;
	while (!(ADC1->ISR & ADC_ISR_ADRDY)); // ADC ready
	ADC1->CR |= ADC_CR_ADSTART;

}


uint16_t ADC_Read(void){
	
    //ADC1->CR |= ADC_CR_ADSTART;
    while(!(ADC1->ISR & ADC_ISR_EOC));

    return ADC1->DR;
	
}


void UART_DMA_Init(void){
	RCC->AHBENR |= RCC_AHBENR_DMA1EN;
	DMA1_Channel2->CCR = 0;
	DMA1_Channel2->CCR |= (2 << DMA_CCR_PL_Pos);  //Priority set  High
	DMA1_Channel2->CCR |= (0 << DMA_CCR_MSIZE_Pos); // 8 bits
	DMA1_Channel2->CCR |= (0 << DMA_CCR_PSIZE_Pos);
	DMA1_Channel2->CCR |= DMA_CCR_DIR; 
	//DMA1_Channel2->CCR &= DMA_CCR_CIRC; //Circularly porbe
	DMA1_Channel2->CCR |= DMA_CCR_MINC;
	DMA1_Channel2->CCR |= DMA_CCR_TCIE;
	
	DMAMUX1_Channel1->CCR = (53 << DMAMUX_CxCR_DMAREQ_ID_Pos);
	
	DMA1_Channel2->CPAR = (uint32_t) &(USART2->TDR);
	NVIC_SetPriority(DMA1_Channel2_3_IRQn, 1);
	NVIC_EnableIRQ(DMA1_Channel2_3_IRQn);
	__enable_irq();
	//DMA1_Channel2->CMAR = (uint32_t)uart_tx;
	//DMA1_Channel2->CNDTR = 20;
	//DMA1_Channel2->CCR |= DMA_CCR_EN;
	
}


int8_t UART_DMA_Tx_String(uint8_t *data, uint16_t len){
	if(uart_tx_busy) return -1;
	//uint16_t len = sizeof(*data)-1;
	if(len == 0 || len > tx_buffer_size) return -2;
	
	uart_tx_busy = 1;
	for(uint16_t i = 0; i < len; i++){
		uart_tx_buff[i] = data[i];
	}
	DMA1_Channel2->CCR &= ~DMA_CCR_EN;
	DMA1_Channel2->CMAR = (uint32_t)uart_tx_buff;
	DMA1_Channel2->CNDTR = len;
	USART2->CR3 |= USART_CR3_DMAT;   // Enable UART DMA TX
  DMA1_Channel2->CCR |= DMA_CCR_EN;
	
	return 0;
}

void UART_DMA_Tx_Number(int32_t num)
{
    char buf[12];                 // enough for -2147483648
    uint8_t *p = &buf[11];        // start from end
    uint16_t len = 0;
    uint8_t negative = 0;

    *p = '\0';                    // string end (optional but safe)

    if (num == 0)
    {
        UART_DMA_Tx_String((uint8_t *)"0", 1);
        return;
    }

    if (num < 0)
    {
        negative = 1;
        num = -num;
    }

    /* build number from end */
    while (num > 0)
    {
        *--p = (num % 10) + '0';
        num /= 10;
        len++;
    }

    if (negative)
    {
        *--p = '-';
        len++;
    }

    /* single DMA transfer */
    UART_DMA_Tx_String((uint8_t *)p, len);
}


void DMA_Init(void){
	
	RCC->AHBENR |= RCC_AHBENR_DMA1EN;
	DMA1_Channel1->CCR = 0;
	DMA1_Channel1->CCR |= (3 << DMA_CCR_PL_Pos);  //Priority set very High
	DMA1_Channel1->CCR |= (1 << DMA_CCR_MSIZE_Pos); // 16 bits
	DMA1_Channel1->CCR |= (1 << DMA_CCR_PSIZE_Pos);
	DMA1_Channel1->CCR &= ~DMA_CCR_DIR; 
	DMA1_Channel1->CCR |= DMA_CCR_CIRC; //Circularly porbe
	DMA1_Channel1->CCR |= DMA_CCR_MINC;
	
	//DMAMUX1_Channel0->CCR = 0;
	DMAMUX1_Channel0->CCR = DMAMUX_CxCR_DMAREQ_ID_0
                      | DMAMUX_CxCR_DMAREQ_ID_2; // 0b0000101 = 5

	
	DMA1_Channel1->CPAR = (uint32_t) &(ADC1->DR);
	DMA1_Channel1->CMAR = (uint32_t)adc_value;
	DMA1_Channel1->CNDTR = 2;
	DMA1_Channel1->CCR |= DMA_CCR_EN;
	
}



void PWM_Init(void){
	
	  // Enable GPIOA clock
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;

    // PA4 as Alternate Function (TIM14_CH1 AF4)
    GPIO_Init(GPIOA, 4, GPIO_MODE_AF, GPIO_OTYPE_PP, GPIO_NOPULL, GPIO_SPEED_HIGH);

    // Set AF4 for PA4
    GPIOA->AFR[0] &= ~(0xF << (4 * 4));
    GPIOA->AFR[0] |=  (4   << (4 * 4));   // AF4

    // Enable TIM14 clock
    RCC->APBENR2 |= RCC_APBENR2_TIM14EN;

    // Timer config
    TIM14->CR1 |= TIM_CR1_ARPE;     // Auto-reload preload enable
    TIM14->CR1 &= ~TIM_CR1_DIR;     // Upcounter

    // PWM Mode 1 on CH1
    TIM14->CCMR1 &= ~TIM_CCMR1_CC1S_Msk;   // CC1 as output
    TIM14->CCMR1 &= ~TIM_CCMR1_OC1M_Msk;
    TIM14->CCMR1 |= (6 << TIM_CCMR1_OC1M_Pos); // PWM mode 1

    TIM14->CCMR1 |= TIM_CCMR1_OC1PE;       // CCR preload enable

    TIM14->CCER &= ~TIM_CCER_CC1P;         // Active high
    TIM14->CCER |= TIM_CCER_CC1E;          // Enable CH1 output

    // Default: 1kHz PWM (assuming 64MHz timer clock)
    TIM14->PSC = 63;        // 64MHz/64 = 1MHz
    TIM14->ARR = 999;       // 1MHz/1000 = 1kHz
    TIM14->CCR1 = 500;      // 50% duty

    // Update registers
    TIM14->EGR |= TIM_EGR_UG;

    // Enable counter
    TIM14->CR1 |= TIM_CR1_CEN;
	
}



// duty_percent: 0..1000
void PWM_Set_Parameter(uint32_t pwm_freq_hz, uint32_t duty_percent)
{
    uint32_t timer_clk = 64000000;   // TIM14 clock
    uint32_t psc = TIM14->PSC + 1;

    // Clamp duty
    if(duty_percent > 1000) duty_percent = 1000;
    if(pwm_freq_hz == 0) pwm_freq_hz = 1;

    // Compute ARR
    uint32_t arr = (timer_clk / (psc * pwm_freq_hz)) - 1;
    TIM14->ARR = arr;

    // Map 0-1000 to CCR1
    TIM14->CCR1 = ((arr + 1) * duty_percent) / 1000;

    TIM14->EGR |= TIM_EGR_UG; // update registers
}




volatile uint32_t last_capture = 0;
volatile uint32_t period_ticks = 0;
volatile uint8_t  capture_done = 0;

void Input_Capture_Init(void){
	
	RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
	GPIO_Init(GPIOA,6,GPIO_MODE_AF,GPIO_OTYPE_PP,GPIO_NOPULL,GPIO_SPEED_HIGH);
	GPIOA->AFR[0] &= ~(0xF << (6 * 4));
	GPIOA->AFR[0] |=  (1   << (6 * 4));   // AF1

	
	RCC->APBENR1 |= RCC_APBENR1_TIM3EN;
	TIM3->CR1	|= TIM_CR1_ARPE;							// When UEV is set update happen
	TIM3->CR1	&= ~TIM_CR1_DIR;
	//TIM3->CR1 |= TIM_CR1_URS;			//Only overflow interrupt
	
	TIM3->CCER &= ~TIM_CCER_CC1E;
	TIM3->CCMR1 &= ~TIM_CCMR1_CC1S_Msk; //CC1
	TIM3->CCMR1 |= (1 << TIM_CCMR1_CC1S_Pos); //CC1 as Input
	TIM3->CCMR1	&= ~TIM_CCMR1_IC1F_Msk;
	TIM3->CCMR1 |= (7 << TIM_CCMR1_IC1F_Pos);
	TIM3->CCMR1 &= ~TIM_CCMR1_IC1PSC_Msk;
	
	    // Capture on rising edge
  TIM3->CCER &= ~TIM_CCER_CC1P;
  TIM3->CCER &= ~TIM_CCER_CC1NP;
	TIM3->DIER |= TIM_DIER_CC1IE;
	 
	TIM3->PSC = 63;
	TIM3->ARR = 0xFFFF;
	
	TIM3->EGR |= TIM_EGR_UG;
	TIM3->CCER |= TIM_CCER_CC1E;
	// Enable NVIC interrupt
  NVIC_EnableIRQ(TIM3_IRQn);
	    // Enable timer
  TIM3->CR1 |= TIM_CR1_CEN;

	
	
}


float Get_Frequency_Hz(void)
{
    if (period_ticks == 0) return 0;

    // Timer tick = 1 us (because PSC=63 at 64MHz)
    // period_ticks = period in microseconds
    return 1000000.0f / period_ticks;
}


float Kp = 10;
float Ki = 0.06;
float Kd = .5;

int main(void){
	
	//Clock Config
	RCC_Clock_Config();
	//GPIO
	//__enable_irq();
	RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
	GPIO_Init(GPIOA,4,GPIO_MODE_OUTPUT,GPIO_OTYPE_PP,GPIO_NOPULL,GPIO_SPEED_LOW);
	//ADC
	UART_DMA_Init();
	UART2_Init();
	DMA_Init();
	ADC_Init();
	LPF_Init();
	LPF_Set_Alpha(0, 5);
	LPF_Set_Alpha(1, 5);
	Timebase_Init(1000);
	Timebase_DownCounter_SS_Set_Securely(0,50);
	Timebase_DownCounter_SS_Set_Securely(1,20);
	char buffer[80];
	PWM_Init();
	PWM_Set_Parameter(10000,0);
	Input_Capture_Init();
	
	uint32_t target_speed = 30;
	uint32_t f = 0;
	uint32_t duty = 0;
	static float integral = 0;
	static float last_err = 0; 
	while(1)
	{
		Timebase_Main_Loop_Executables();
		uint32_t adc_raw_0 = adc_value[0];
		uint32_t adc_filtered_0 = LPF_Get_Filtered_Value(0, adc_raw_0);
		uint32_t adc_raw_1 = adc_value[1];
		uint32_t adc_filtered_1 = LPF_Get_Filtered_Value(1, adc_raw_1);

		//static int32_t duty = 0;

		if(capture_done)
		{
				capture_done = 0;

				f = Get_Frequency_Hz();
			
		}

		if(Timebase_DownCounter_SS_Continuous_Expired_Event(1)) // 10ms loop
		{
				float err = (float)target_speed - (float)f;  // current speed error

				// Anti-windup: only integrate if duty not saturated
				//if(!((duty >= 1000 && err > 0) || (duty <= 200 && err < 0)))
				//		integral += err;

				// Derivative term (rate of change of error)
				float derivative = err - last_err;

				// PID output (delta)
				int32_t delta = (int32_t)(Kp*err + Ki*integral + Kd*derivative);

				// Rate limiter: prevent sudden huge jumps
				int32_t max_delta = 50;  // max change in duty per 10ms
				if(delta > max_delta) delta = max_delta;
				if(delta < -max_delta) delta = -max_delta;

				// Update duty
				duty += delta;

				// Clamp duty to safe range
				if(duty < 200) duty = 200;
				if(duty > 1000) duty = 1000;

				// Apply PWM
				PWM_Set_Parameter(10000, duty);

				// Save error for next derivative calculation
				last_err = err;
		}
				

		
		if(Timebase_DownCounter_SS_Continuous_Expired_Event(0)){
				sprintf(buffer,"Speed=%d\r\n",f);	
				UART_DMA_Tx_String((uint8_t*)buffer, strlen(buffer));
		}

	}

}

void ADC1_IRQHandler(void)
{
    if (ADC1->ISR & ADC_ISR_EOC)
    {
        uint16_t val = ADC1->DR;   // MUST read DR to clear EOC

        adc_value[adc_index] = val;

        adc_index++;
        if (adc_index >= 2)
            adc_index = 0;
    }
}


void DMA1_Channel2_3_IRQHandler(void){
		
		if(DMA1->ISR & DMA_ISR_TCIF2){
			uart_tx_busy = 0;
			DMA1->IFCR = DMA_IFCR_CTCIF2;
      DMA1_Channel2->CCR &= ~DMA_CCR_EN;
      USART2->CR3 &= ~USART_CR3_DMAT;
		}
	
}


void TIM3_IRQHandler(void){
	
	if(TIM3->SR & TIM_SR_CC1IF){
		
		TIM3->SR &= ~TIM_SR_CC1IF;	
		uint32_t capture = TIM3->CCR1;
    if (capture >= last_capture)
    
			period_ticks = capture - last_capture;
    
		else
      period_ticks = (0xFFFF - last_capture) + capture + 1;
		
		last_capture = capture;
    capture_done = 1;
	}
	
}



