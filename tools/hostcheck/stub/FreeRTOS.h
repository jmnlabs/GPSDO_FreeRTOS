#pragma once
#include <stdint.h>
typedef void* SemaphoreHandle_t;
typedef void* QueueHandle_t;
typedef void* EventGroupHandle_t;
typedef void* TaskHandle_t;
typedef uint32_t TickType_t;
typedef uint32_t EventBits_t;
typedef int BaseType_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY 0xFFFFFFFFu
#define pdMS_TO_TICKS(x) (x)
static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t,TickType_t){return pdTRUE;}
static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t){return pdTRUE;}
static inline EventBits_t xEventGroupSetBits(EventGroupHandle_t,EventBits_t){return 0;}
static inline EventBits_t xEventGroupClearBits(EventGroupHandle_t,EventBits_t){return 0;}
static inline EventBits_t xEventGroupGetBits(EventGroupHandle_t){return 0;}
static inline EventBits_t xEventGroupWaitBits(EventGroupHandle_t,EventBits_t,BaseType_t,BaseType_t,TickType_t){return 0;}
static inline TickType_t xTaskGetTickCount(void){return 0;}
static inline void vTaskDelay(TickType_t){}
static inline BaseType_t xQueueSend(QueueHandle_t,const void*,TickType_t){return pdTRUE;}
static inline BaseType_t xQueueReceive(QueueHandle_t,void*,TickType_t){return pdFALSE;}
static inline uint32_t ulTaskNotifyTake(BaseType_t,TickType_t){return 0;}
static inline void xTaskNotifyGive(TaskHandle_t){}
static inline unsigned uxTaskGetStackHighWaterMark(TaskHandle_t){return 0;}
static inline unsigned xPortGetFreeHeapSize(void){return 0;}
static inline void vTaskDelayUntil(TickType_t*,TickType_t){}
static inline void xTaskCreate(void(*)(void*),const char*,unsigned,void*,unsigned,TaskHandle_t*){}
#define taskSCHEDULER_NOT_STARTED 0
#define taskSCHEDULER_RUNNING     2
#define taskSCHEDULER_SUSPENDED   1
static inline BaseType_t xTaskGetSchedulerState(void){return taskSCHEDULER_RUNNING;}
static inline BaseType_t xQueueSendFromISR(QueueHandle_t,const void*,BaseType_t*){return 1;}
static inline void vTaskNotifyGiveFromISR(TaskHandle_t,BaseType_t*){}
static inline BaseType_t xSemaphoreGiveFromISR(SemaphoreHandle_t,BaseType_t*){return 1;}
static inline EventBits_t xEventGroupSetBitsFromISR(EventGroupHandle_t,EventBits_t,BaseType_t*){return 0;}
#define portYIELD_FROM_ISR(x) ((void)(x))
#define taskENTER_CRITICAL() ((void)0)
#define taskEXIT_CRITICAL()  ((void)0)
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void){return (SemaphoreHandle_t)1;}
static inline SemaphoreHandle_t xSemaphoreCreateBinary(void){return (SemaphoreHandle_t)1;}
static inline QueueHandle_t xQueueCreate(unsigned,unsigned){return (QueueHandle_t)1;}
static inline EventGroupHandle_t xEventGroupCreate(void){return (EventGroupHandle_t)1;}
#define taskYIELD() ((void)0)
#define portTICK_PERIOD_MS 1
static inline char* pcTaskGetName(TaskHandle_t){return (char*)"stub";}
static inline void vTaskSuspendAll(void){}
static inline BaseType_t xTaskResumeAll(void){return 0;}

/* The sketch starts the scheduler and uses the priority ceiling in
 * gpsdo_config.h's task-priority macros; no .cpp does either. */
#ifndef configMAX_PRIORITIES
#define configMAX_PRIORITIES 7
#endif
static inline void vTaskStartScheduler(void){}


/* The hooks are deliberately NOT declared here, because the real FreeRTOS
 * headers do not declare them either — tasks.c calls them from C and nothing
 * on the C++ side ever sees a prototype. That absence is the whole mechanism
 * behind the sketch error this check exists to catch: with no declaration in
 * scope, the Arduino builder's auto-generated C++ prototype is the FIRST
 * declaration, and an extern "C" definition below it then conflicts. Declaring
 * them here would silently make that bug compile. */
