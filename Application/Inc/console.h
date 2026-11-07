#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>

/* Initialize once before application tasks start. Console writes are task-only,
 * best effort, and may return a partial count or fail when outputs are busy. */
bool console_init(void);

#endif
