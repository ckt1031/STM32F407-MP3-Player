#ifndef TEST_CMSIS_OS2_H
#define TEST_CMSIS_OS2_H
#include <stddef.h>
#include <stdint.h>
typedef void *osMessageQueueId_t;
typedef void *osThreadId_t;
typedef enum { osOK, osError, osErrorTimeout, osErrorResource } osStatus_t;
typedef void *osMutexId_t;
typedef struct {
  uint32_t attr_bits;
} osMutexAttr_t;
#define osMutexPrioInherit 1U
#define osFlagsWaitAny 0U
#define osFlagsError 0x80000000U
osMutexId_t osMutexNew(const osMutexAttr_t *attributes);
osStatus_t osMutexAcquire(osMutexId_t mutex, uint32_t timeout);
osStatus_t osMutexRelease(osMutexId_t mutex);
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags);
uint32_t osThreadFlagsWait(uint32_t flags, uint32_t options, uint32_t timeout);
#define osWaitForever UINT32_MAX
osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const void *attr);
osStatus_t osMessageQueuePut(osMessageQueueId_t queue, const void *item,
                             uint8_t priority, uint32_t timeout);
osStatus_t osMessageQueueGet(osMessageQueueId_t queue, void *item,
                             uint8_t *priority, uint32_t timeout);
osStatus_t osMessageQueueReset(osMessageQueueId_t queue);
uint32_t osMessageQueueGetCount(osMessageQueueId_t queue);
osStatus_t osDelay(uint32_t ticks);
uint32_t osKernelGetTickCount(void);
uint32_t osKernelGetTickFreq(void);
osThreadId_t osThreadGetId(void);
uint32_t osThreadGetStackSpace(osThreadId_t thread);
int32_t osKernelLock(void);
int32_t osKernelRestoreLock(int32_t lock);
#endif
