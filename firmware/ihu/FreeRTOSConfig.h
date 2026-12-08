#pragma once
#include <stdint.h>
extern void ihu_runtime_panic(unsigned reason);
#define configUSE_PREEMPTION 1
#define configUSE_TIME_SLICING 1
#ifdef IHU_STM32
#define configCPU_CLOCK_HZ 16000000
#define configENABLE_MPU 0
#define configENABLE_FPU 0
#define xPortPendSVHandler PendSV_Handler
#define vPortSVCHandler SVC_Handler
#define xPortSysTickHandler SysTick_Handler
#else
#define configCPU_CLOCK_HZ 125000000
#endif
#define configTICK_RATE_HZ 1000
#define configMAX_PRIORITIES 6
#define configMINIMAL_STACK_SIZE 256
#define configMAX_TASK_NAME_LEN 16
#define configUSE_16_BIT_TICKS 0
#define configNUMBER_OF_CORES 1
#define configUSE_CORE_AFFINITY 0
#define configUSE_TICKLESS_IDLE 0
#define configSUPPORT_STATIC_ALLOCATION 1
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
#define configUSE_MUTEXES 1
#define configUSE_RECURSIVE_MUTEXES 1
#define configUSE_COUNTING_SEMAPHORES 1
#define configUSE_TASK_NOTIFICATIONS 1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES 1
/* RP2040 SDK synchronization interop defers event-group ISR wakeups. */
#define configUSE_TIMERS 1
#define configTIMER_TASK_PRIORITY 4
#define configTIMER_QUEUE_LENGTH 16
#define configTIMER_TASK_STACK_DEPTH 256
#define INCLUDE_xTimerPendFunctionCall 1
#define configUSE_IDLE_HOOK 1
#define configUSE_TICK_HOOK 0
#define configCHECK_FOR_STACK_OVERFLOW 2
#define configUSE_MALLOC_FAILED_HOOK 0
/* snprintf/sscanf run in both the application and USB task. */
#if defined(IHU_STM32) || (defined(PICO_RP2040) && PICO_RP2040)
#define configUSE_NEWLIB_REENTRANT 1
#endif
#define configUSE_TRACE_FACILITY 1
#define configUSE_STATS_FORMATTING_FUNCTIONS 0
#define configGENERATE_RUN_TIME_STATS 0
#define INCLUDE_vTaskDelay 1
#define INCLUDE_vTaskDelayUntil 1
#define INCLUDE_vTaskSuspend 1
#define INCLUDE_xTaskGetSchedulerState 1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define configASSERT(x) do {if(!(x))ihu_runtime_panic(1);} while(0)
