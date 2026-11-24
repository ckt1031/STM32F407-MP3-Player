#ifndef TEST_CMSIS_OS2_H
#define TEST_CMSIS_OS2_H

#include <stdint.h>

typedef void *osThreadId_t;
typedef enum { osKernelReady, osKernelRunning, osKernelLocked } osKernelState_t;

uint32_t osKernelGetTickCount(void);
uint32_t osKernelGetTickFreq(void);
osKernelState_t osKernelGetState(void);
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags);

#endif
