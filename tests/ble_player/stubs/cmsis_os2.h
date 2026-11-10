#ifndef CMSIS_OS2_H
#define CMSIS_OS2_H
#include <stdint.h>
typedef void *osMessageQueueId_t;
typedef int osStatus_t;
#define osOK 0
osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const void *attr);
osStatus_t osMessageQueuePut(osMessageQueueId_t queue, const void *value,
                             uint8_t priority, uint32_t timeout);
osStatus_t osMessageQueueGet(osMessageQueueId_t queue, void *value,
                             uint8_t *priority, uint32_t timeout);
#endif
