#ifndef CMSIS_OS2_H
#define CMSIS_OS2_H
#include <stdint.h>
typedef void *osMessageQueueId_t;
typedef void *osThreadId_t;
typedef int osStatus_t;
#define osOK 0
#define osFlagsWaitAny 0U
#define osFlagsError 0x80000000U
uint32_t osThreadFlagsWait(uint32_t flags, uint32_t options, uint32_t timeout);
uint32_t osKernelGetTickFreq(void);
uint32_t osKernelGetTickCount(void);
int32_t osDelay(uint32_t ticks);
void osThreadExit(void);
osThreadId_t osThreadGetId(void);
uint32_t osThreadFlagsGet(void);
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags);
uint32_t osThreadFlagsClear(uint32_t flags);
osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const void *attr);
osStatus_t osMessageQueuePut(osMessageQueueId_t queue, const void *value,
                             uint8_t priority, uint32_t timeout);
osStatus_t osMessageQueueGet(osMessageQueueId_t queue, void *value,
                             uint8_t *priority, uint32_t timeout);
osStatus_t osMessageQueueReset(osMessageQueueId_t queue);
osStatus_t osMessageQueueDelete(osMessageQueueId_t queue);
#endif
