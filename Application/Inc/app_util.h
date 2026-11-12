#ifndef APP_UTIL_H
#define APP_UTIL_H

#include "cmsis_os2.h"
#include <stdint.h>

/* Number of elements in a true array, not a pointer. */
#define APP_ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

/* Convert milliseconds to RTOS ticks, rounding up so a nonzero delay never
 * becomes zero ticks. */
#define APP_MS_TO_TICKS(ms)                                                    \
  ((uint32_t)(((uint64_t)(ms) * osKernelGetTickFreq() + 999U) / 1000U))

#endif
