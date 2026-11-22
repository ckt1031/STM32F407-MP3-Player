#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>
#include <stddef.h>

/* Initialize before application tasks start. Logging is task-only and best
 * effort: output is discarded before initialization or when the queue is full.
 */
bool console_init(void);

#ifdef AUDIO_BENCHMARK
/* Audio task only, with playback stopped. Waits for console queue space. */
void console_write_benchmark(const char *data, size_t size);
#endif

#endif
