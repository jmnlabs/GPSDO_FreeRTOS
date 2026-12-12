#pragma once
#include <stdint.h>
typedef struct { volatile uint32_t CR1,CR2,SMCR,DIER,SR,EGR,CCMR1,CCMR2,CCER,CNT,PSC,ARR,RCR,CCR1,CCR2,CCR3,CCR4,BDTR,DCR,DMAR,OR; } TIM_TypeDef;
typedef struct { volatile uint32_t MODER,OTYPER,OSPEEDR,PUPDR,IDR,ODR,BSRR,LCKR,AFR[2]; } GPIO_TypeDef;
typedef struct { volatile uint32_t CR,PLLCFGR,CFGR,CIR,AHB1RSTR,AHB2RSTR,r0,r1,APB1RSTR,APB2RSTR,r2,r3,AHB1ENR,AHB2ENR,r4,r5,APB1ENR,APB2ENR,CSR; } RCC_TypeDef;
typedef struct { volatile uint32_t ACR,KEYR,OPTKEYR,SR,CR,OPTCR; } FLASH_TypeDef;
typedef struct { volatile uint32_t CR,NDTR,PAR,M0AR,M1AR,FCR; } DMA_Stream_TypeDef;
typedef struct { volatile uint32_t LISR,HISR,LIFCR,HIFCR; } DMA_TypeDef;
extern TIM_TypeDef  *TIM1,*TIM2,*TIM3,*TIM4,*TIM5,*TIM9,*TIM10,*TIM11;
extern GPIO_TypeDef *GPIOA,*GPIOB,*GPIOC;
extern RCC_TypeDef  *RCC;
extern FLASH_TypeDef *FLASH;
extern DMA_TypeDef  *DMA1,*DMA2;
extern DMA_Stream_TypeDef *DMA1_Stream6;
#define TIM_SMCR_ECE 0x4000u
#define DMA_SxCR_CHSEL_Pos 25u
#define DMA_SxCR_EN 1u
#define __disable_irq() ((void)0)
#define __enable_irq()  ((void)0)
#define HAL_OK 0
typedef int HAL_StatusTypeDef;
typedef struct { uint32_t TypeErase, Sector, NbSectors, VoltageRange, Banks; } FLASH_EraseInitTypeDef;
static inline HAL_StatusTypeDef HAL_FLASH_Unlock(void){return 0;}
static inline HAL_StatusTypeDef HAL_FLASH_Lock(void){return 0;}
static inline HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef*,uint32_t*){return 0;}
static inline HAL_StatusTypeDef HAL_FLASH_Program(uint32_t,uint32_t,uint64_t){return 0;}
#define FLASH_TYPEERASE_SECTORS 0
#define FLASH_VOLTAGE_RANGE_3 0
#define FLASH_TYPEPROGRAM_WORD 0
#define FLASH_TYPEPROGRAM_BYTE 1
#define FLASH_SECTOR_7 7
static inline uint32_t HAL_FLASH_GetError(void){return 0;}
#define FLASH_FLAG_EOP 1
#define FLASH_FLAG_OPERR 2
#define FLASH_FLAG_WRPERR 4
#define FLASH_FLAG_PGAERR 8
#define FLASH_FLAG_PGPERR 16
#define FLASH_FLAG_PGSERR 32
#define __HAL_FLASH_CLEAR_FLAG(x) ((void)0)
#define __HAL_RCC_TIM4_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM2_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM3_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM9_CLK_ENABLE() ((void)0)
#define __HAL_RCC_DMA1_CLK_ENABLE() ((void)0)
#define __HAL_RCC_DMA2_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOC_CLK_ENABLE() ((void)0)
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
static inline void HAL_GPIO_Init(GPIO_TypeDef*, GPIO_InitTypeDef*){}
#define GPIO_MODE_AF_PP 2
#define GPIO_NOPULL 0
#define GPIO_SPEED_FREQ_VERY_HIGH 3
#define GPIO_SPEED_FREQ_HIGH 2
#define GPIO_AF2_TIM4 2
#define GPIO_AF1_TIM2 1
#define GPIO_PIN_9 (1u<<9)
#define DMA_HIFCR_CDMEIF6 0
#define DMA_HIFCR_CFEIF6 0
#define DMA_HIFCR_CHTIF6 0
#define DMA_HIFCR_CTCIF6 0
#define DMA_HIFCR_CTEIF6 0
#define DMA_SxCR_CIRC 0
#define DMA_SxCR_DBM 0
#define DMA_SxCR_DIR_Pos 0
#define DMA_SxCR_MINC 0
#define DMA_SxCR_MSIZE_Pos 0
#define DMA_SxCR_PL_Pos 0
#define DMA_SxCR_PSIZE_Pos 0
#define RCC_DMA1_CLK_ENABLE 0
#define RCC_GPIOB_CLK_ENABLE 0
#define RCC_TIM4_CLK_ENABLE 0
#define TIM_CCER_CC4E 0
#define TIM_CCMR2_CC4S 0
#define TIM_CCMR2_OC4M 0
#define TIM_CCMR2_OC4M_P 0
#define TIM_CCMR2_OC4PE 0
#define TIM_CR1_ARPE 0
#define TIM_CR1_CEN 0
#define TIM_DIER_UDE 0
#define TIM_EGR_UG 0
#define TIM_CCMR2_OC4M_Pos 12u
#define TIM_CCMR2_CC4S_Pos 8u
/* TIM3 CH2 — the TFT backlight PWM on PB5 (gpsdo_backlight.cpp). */
#define GPIO_AF2_TIM3 2
#define GPIO_PIN_5 (1u<<5)
#define GPIO_SPEED_FREQ_LOW 0
#define TIM_CCER_CC2E 0
#define TIM_CCMR1_CC2S 0
#define TIM_CCMR1_OC2M 0
#define TIM_CCMR1_OC2PE 0
#define TIM_CCMR1_OC2M_Pos 12u
#define TIM_CCMR1_CC2S_Pos 8u
#define DMA_SxCR_DIR_Pos 6u
#define DMA_SxCR_PL_Pos 16u
#define DMA_SxCR_MSIZE_Pos 13u
#define DMA_SxCR_PSIZE_Pos 11u

/* The APB1 clock and its prescaler - pwm24_timer_hz() (build 67). The values
 * are CMSIS's; the frequency is what the BlackPill's core sets up. */
#define RCC_CFGR_PPRE1       (7u<<10)
#define RCC_CFGR_PPRE1_2     (4u<<10)
#define RCC_CFGR_PPRE1_DIV1  0u
static inline uint32_t HAL_RCC_GetPCLK1Freq(void){return 48000000u;}

/* Reset-cause flags — print_reset_cause() in the sketch. */
#define RCC_CSR_PORRSTF  (1u<<27)
#define RCC_CSR_BORRSTF  (1u<<25)
#define RCC_CSR_PINRSTF  (1u<<26)
#define RCC_CSR_SFTRSTF  (1u<<28)
#define RCC_CSR_IWDGRSTF (1u<<29)
#define RCC_CSR_WWDGRSTF (1u<<30)
#define RCC_CSR_LPWRRSTF (1u<<31)
#define RCC_CSR_RMVF     (1u<<24)

/* ADC1 through its registers, and the capture flag polled at the PPS edge -
 * the LTIC read (gpsdo_tasks.cpp). As in CMSIS, ADC1_COMMON is a macro. */
typedef struct { volatile uint32_t SR,CR1,CR2,SMPR1,SMPR2,JOFR1,JOFR2,JOFR3,JOFR4,HTR,LTR,SQR1,SQR2,SQR3,JSQR,JDR1,JDR2,JDR3,JDR4,DR; } ADC_TypeDef;
typedef struct { volatile uint32_t CSR,CCR,CDR; } ADC_Common_TypeDef;
extern ADC_TypeDef        *ADC1;
extern ADC_Common_TypeDef *stub_adc1_common;
#define ADC1_COMMON stub_adc1_common
#define ADC_SR_EOC           (1u<<1)
#define ADC_CR2_ADON         (1u<<0)
#define ADC_CR2_EOCS         (1u<<10)
#define ADC_CR2_SWSTART      (1u<<30)
#define ADC_CCR_ADCPRE       (3u<<16)
#define ADC_CCR_ADCPRE_0     (1u<<16)
#define ADC_CCR_TSVREFE      (1u<<23)
#define RCC_APB2ENR_ADC1EN   (1u<<8)
#define RCC_APB2RSTR_ADCRST  (1u<<8)
#define TIM_SR_CC3IF         (1u<<3)
