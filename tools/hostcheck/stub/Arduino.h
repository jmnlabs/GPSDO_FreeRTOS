#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef uint8_t byte;
#define DEC 10
#define HEX 16
class Print {
public:
  virtual size_t write(uint8_t) { return 1; }
  virtual size_t write(const uint8_t*, size_t n) { return n; }
  size_t print(const char*){return 0;} size_t print(char){return 0;}
  size_t print(int,int=DEC){return 0;} size_t print(unsigned,int=DEC){return 0;}
  size_t print(long,int=DEC){return 0;} size_t print(unsigned long,int=DEC){return 0;}
  size_t print(double,int=2){return 0;} size_t print(float,int=2){return 0;}
  size_t println(const char*){return 0;} size_t println(char){return 0;}
  size_t println(int,int=DEC){return 0;} size_t println(unsigned,int=DEC){return 0;}
  size_t println(long,int=DEC){return 0;} size_t println(unsigned long,int=DEC){return 0;}
  size_t println(double,int=2){return 0;} size_t println(float,int=2){return 0;}
  size_t println(){return 0;}
  size_t printf(const char*,...){return 0;}
  virtual int availableForWrite(void){return 0;}
};
class Stream : public Print {
public:
  virtual int available(){return 0;}
  virtual int read(){return -1;}
  virtual int peek(){return -1;}
  virtual void flush(){}
  void begin(unsigned long){}
};
class HardwareSerial : public Stream {
public:
  operator bool() const { return true; }   /* while (!Serial) in the sketch */
  HardwareSerial(){}
  HardwareSerial(int,int){}      /* Serial2(PA3, PA2) in the sketch */
  void end(){}
  void flush(){}
  void begin(unsigned long,int=0){}
};
static HardwareSerial Serial, Serial1;
/* The sketch defines Serial2 itself under the Bluetooth switches — the real
 * core does not provide one for this variant. */
#ifndef GPSDO_STUB_SKETCH
static HardwareSerial Serial2;
#endif
#define F(x) x
#define PROGMEM
static inline void noInterrupts(){}
static inline void interrupts(){}
static inline unsigned long millis(){return 0;}
static inline unsigned long micros(){return 0;}
static inline void delay(unsigned long){}
static inline void delayMicroseconds(unsigned){}
static inline long map(long x,long a,long b,long c,long d){return c+(x-a)*(d-c)/(b-a);}
static inline char* dtostrf(double,signed char,unsigned char,char*s){return s;}
#define HIGH 1
#define LOW 0

static inline long arduino_random(long n){return rand()%(n?n:1);}
#define random(n) arduino_random(n)
static inline char* ltoa(long v,char*s,int){ sprintf(s,"%ld",v); return s; }
static inline void NVIC_SystemReset(void){}
static inline int analogRead(int){return 0;}
static inline void digitalWrite(int,int){}
static inline int digitalRead(int){return 0;}
static inline void pinMode(int,int){}
#define PA0 (100+0)
#define PA1 (100+1)
#define PA2 (100+2)
#define PA3 (100+3)
#define PA4 (100+4)
#define PA5 (100+5)
#define PA6 (100+6)
#define PA7 (100+7)
#define PA8 (100+8)
#define PA9 (100+9)
#define PA10 (100+10)
#define PA11 (100+11)
#define PA12 (100+12)
#define PA13 (100+13)
#define PA14 (100+14)
#define PA15 (100+15)
#define PB0 (200+0)
#define PB1 (200+1)
#define PB2 (200+2)
#define PB3 (200+3)
#define PB4 (200+4)
#define PB5 (200+5)
#define PB6 (200+6)
#define PB7 (200+7)
#define PB8 (200+8)
#define PB9 (200+9)
#define PB10 (200+10)
#define PB11 (200+11)
#define PB12 (200+12)
#define PB13 (200+13)
#define PB14 (200+14)
#define PB15 (200+15)
#define PC0 (300+0)
#define PC1 (300+1)
#define PC2 (300+2)
#define PC3 (300+3)
#define PC4 (300+4)
#define PC5 (300+5)
#define PC6 (300+6)
#define PC7 (300+7)
#define PC8 (300+8)
#define PC9 (300+9)
#define PC10 (300+10)
#define PC11 (300+11)
#define PC12 (300+12)
#define PC13 (300+13)
#define PC14 (300+14)
#define PC15 (300+15)
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2

#define AVREF 200
#define INPUT_ANALOG 3
#define INPUT_PULLDOWN 4
#define OUTPUT_OPEN_DRAIN 5
static inline void analogWrite(int,int){}
static inline void analogWriteFrequency(uint32_t){}
static inline void analogWriteResolution(int){}
static inline void analogReadResolution(int){}
typedef int PinName;
static inline PinName digitalPinToPinName(int p){return p;}
#define STM_PIN(x)  ((x)%16)
#define STM_PORT(x) ((x)/100-1)
struct GPIO_TypeDef_fwd;
static inline void* get_GPIO_Port(int){return 0;}
#define STM_LL_GPIO_PIN(x) (1u<<((x)%16))

/* LL GPIO. The sketch sets an alternate function by hand and reaches these
 * through the STM32 core's stm32f4xx_ll_gpio.h, which the real Arduino.h pulls
 * in. Taking void* keeps them compatible with get_GPIO_Port() above. */
static inline void LL_GPIO_SetAFPin_0_7 (void*,uint32_t,uint32_t){}
static inline void LL_GPIO_SetAFPin_8_15(void*,uint32_t,uint32_t){}
static inline void LL_GPIO_SetPinMode   (void*,uint32_t,uint32_t){}
#define LL_GPIO_MODE_ALTERNATE 2u

/* The real Arduino.h reaches the device header through the core; the sketch
 * reads RCC->CSR having included nothing else. */
#include "stm32f4xx_hal.h"

/* CMSIS debug block. The per-task load accounting reads the DWT cycle counter,
 * which the core exposes through core_cm4.h on the target. */
typedef struct { volatile uint32_t CTRL, CYCCNT; } DWT_Type_stub;
typedef struct { volatile uint32_t DHCSR, DCRSR, DCRDR, DEMCR; } CoreDebug_Type_stub;
/* Defined as MACROS, exactly as CMSIS does, so that the #if defined(DWT) guard
 * in gpsdo_health.cpp takes the real branch here. Declared as externs first,
 * the guard went the other way and the cycle-counter code was never compiled by
 * any of the eleven configurations — a stub that quietly disables the thing it
 * is standing in for is worse than no stub. */
static DWT_Type_stub       g_stub_dwt;
static CoreDebug_Type_stub g_stub_coredebug;
#define DWT       (&g_stub_dwt)
#define CoreDebug (&g_stub_coredebug)
#define CoreDebug_DEMCR_TRCENA_Msk  (1u << 24)
#define DWT_CTRL_CYCCNTENA_Msk      (1u)

/* CMSIS core intrinsics. The real Arduino.h reaches these through the STM32
 * core's stm32f4xx.h -> core_cm4.h chain, so a translation unit that includes
 * only Arduino.h still gets them on the target. gpsdo_dac_ext.cpp does exactly that
 * around its 24-bit shift-out. */
#ifndef __disable_irq
#define __disable_irq() ((void)0)
#endif
#ifndef __enable_irq
#define __enable_irq()  ((void)0)
#endif

/* HardwareTimer — the sketch owns the input-capture and 2 Hz timers; the .cpp
 * files reach the same peripherals through the registers instead. */
#define TIMER_INPUT_CAPTURE_RISING 1
#define TIMER_OUTPUT_COMPARE       2
#define HERTZ_FORMAT               1
#define MICROSEC_FORMAT            2
class HardwareTimer {
public:
  HardwareTimer(TIM_TypeDef*){}
  void setMode(uint32_t,uint32_t,int=0){}
  void setOverflow(uint32_t,uint32_t=0){}
  void setPrescaleFactor(uint32_t){}
  void setCount(uint32_t){}
  uint32_t getCount(){return 0;}
  void attachInterrupt(void(*)()){}
  void attachInterrupt(uint32_t,void(*)()){}
  void resume(){}
  void pause(){}
  void refresh(){}
};
