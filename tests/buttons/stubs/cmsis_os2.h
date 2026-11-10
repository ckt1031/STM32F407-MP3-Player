#ifndef CMSIS_OS2_H
#define CMSIS_OS2_H
#include <stdint.h>
typedef void *osThreadId_t;
#define osWaitForever UINT32_MAX
#define osFlagsError 0x80000000U
uint32_t osKernelGetTickFreq(void);
uint32_t osKernelGetTickCount(void);
uint32_t osThreadFlagsWait(uint32_t flags, uint32_t options, uint32_t timeout);
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags);
#define osFlagsWaitAny 0U
#endif
