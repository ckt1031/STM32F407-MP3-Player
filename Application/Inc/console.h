#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>

/* Initialize before application tasks start. Logging is task-only and best
 * effort: output is discarded before initialization or when the queue is full.
 */
bool console_init(void);

#endif
