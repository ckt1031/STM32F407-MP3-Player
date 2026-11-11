#ifndef FREERTOS_H
#define FREERTOS_H
#include <stddef.h>
typedef int BaseType_t;
#define pdFALSE 0
#define pdPASS 1
#define portYIELD_FROM_ISR(woken) ((void)(woken))
#endif
