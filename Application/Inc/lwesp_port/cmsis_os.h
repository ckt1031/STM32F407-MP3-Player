#ifndef LWESP_CMSIS_OS_H
#define LWESP_CMSIS_OS_H

#include "cmsis_os2.h"

/* Upstream uses two legacy names. The configured RTOS tick is 1 millisecond. */
typedef osPriority_t osPriority;
#define osKernelSysTick osKernelGetTickCount

#endif
