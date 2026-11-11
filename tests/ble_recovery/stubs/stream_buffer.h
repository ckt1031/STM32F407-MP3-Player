#ifndef STREAM_BUFFER_H
#define STREAM_BUFFER_H
#include "FreeRTOS.h"
typedef void *StreamBufferHandle_t;
StreamBufferHandle_t xStreamBufferCreate(size_t capacity, size_t trigger);
size_t xStreamBufferSendFromISR(StreamBufferHandle_t stream, const void *data,
                                size_t length, BaseType_t *woken);
size_t xStreamBufferReceive(StreamBufferHandle_t stream, void *data,
                            size_t length, unsigned int timeout);
BaseType_t xStreamBufferReset(StreamBufferHandle_t stream);
void vStreamBufferDelete(StreamBufferHandle_t stream);
#endif
