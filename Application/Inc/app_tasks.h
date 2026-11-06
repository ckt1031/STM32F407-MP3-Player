#ifndef APP_TASKS_H
#define APP_TASKS_H

#include "cmsis_os2.h"

/* These handles remain valid for the lifetime of the UI and storage tasks. */
extern osThreadId_t UserInterfaceHandle;
extern osThreadId_t StorageHandle;

/* Called once by MainTask after the kernel has started. */
void app_tasks_start(void);

#endif
