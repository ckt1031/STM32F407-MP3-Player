#ifndef AUDIO_PERF_H
#define AUDIO_PERF_H

#include "stm32f4xx_hal.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
  AUDIO_PERF_DECODE,
  AUDIO_PERF_DSP,
  AUDIO_PERF_SD_READ,
  AUDIO_PERF_COPY,
  AUDIO_PERF_SPECTRUM,
  AUDIO_PERF_STAGE_COUNT,
} audio_perf_stage_t;

/* One completed playback window. The Audio task fills this and the UI task
 * reads it through a queue, so no measurement state is accessed concurrently. */
typedef struct {
  uint32_t window_ms;
  uint32_t half_cycle_budget;
  uint32_t cycles[AUDIO_PERF_STAGE_COUNT];
  uint32_t half_cycles;
  uint32_t half_count;
} audio_perf_snapshot_t;

static inline uint32_t audio_perf_now(void) { return DWT->CYCCNT; }

/* Create the snapshot queue and enable DWT. Call before application tasks. */
bool audio_perf_init(void);

/* Audio task only. Start a measurement window for one playback session. */
void audio_perf_start(uint32_t sample_rate);

/* Audio task only. Add one measured operation to a stage. */
void audio_perf_record(audio_perf_stage_t stage, uint32_t cycles);

/* Audio task only. Add one completed output half and its preparation time. */
void audio_perf_record_half(uint32_t cycles);

/* Audio task only. Publish a snapshot when the current window is complete. */
void audio_perf_service(void);

/* Audio task only. Publish the final partial window and stop measuring. */
void audio_perf_finish(void);

/* UI task only. Copy the newest snapshot, discarding older ones. */
bool audio_perf_read(audio_perf_snapshot_t *snapshot);

#endif
