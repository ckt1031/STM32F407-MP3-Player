#ifndef AUDIO_BENCHMARK_H
#define AUDIO_BENCHMARK_H

#ifdef AUDIO_BENCHMARK

#include "audio/audio.h"
#include "stm32f4xx_hal.h"
#include <stddef.h>

typedef enum {
  AUDIO_BENCH_WAKE,
  AUDIO_BENCH_READY,
  AUDIO_BENCH_REFILL,
  AUDIO_BENCH_COPY,
  AUDIO_BENCH_SD_LOCK,
  AUDIO_BENCH_SD_READ,
  AUDIO_BENCH_DECODE,
  AUDIO_BENCH_DSP,
  AUDIO_BENCH_METRIC_COUNT,
} audio_benchmark_metric_t;

typedef enum {
  AUDIO_BENCH_REFILL_REJECTED,
  AUDIO_BENCH_DMA_QUEUE_FULL,
  AUDIO_BENCH_DMA_ERROR,
  AUDIO_BENCH_DMA_TIMEOUT,
  AUDIO_BENCH_FAULT_COUNT,
} audio_benchmark_fault_t;

static inline uint32_t audio_benchmark_now(void) { return DWT->CYCCNT; }

typedef struct {
  uint32_t cycles;
  uint32_t ms;
} audio_benchmark_stamp_t;

static inline audio_benchmark_stamp_t audio_benchmark_stamp(void) {
  return (audio_benchmark_stamp_t){audio_benchmark_now(), HAL_GetTick()};
}

/* The Audio task owns all session data. The DMA ISR may timestamp events and
 * increment fault counters. Start before enabling DMA and report after stop. */
void audio_benchmark_start(const char *filename, uint32_t sample_rate);
void audio_benchmark_finish(audio_state_t state);
void audio_benchmark_controls(uint8_t volume, audio_speed_t speed,
                              audio_filter_t filter, audio_eq_t eq);
void audio_benchmark_wake(audio_benchmark_stamp_t completion);
void audio_benchmark_ready(audio_benchmark_stamp_t ready);
void audio_benchmark_copied(uint32_t start, audio_benchmark_stamp_t end,
                            uint32_t before, uint32_t after);
void audio_benchmark_record(audio_benchmark_metric_t metric, uint64_t cycles,
                            size_t work);
void audio_benchmark_record_sd(audio_benchmark_metric_t metric,
                               audio_benchmark_stamp_t start);
void audio_benchmark_fault(audio_benchmark_fault_t fault);

#ifdef AUDIO_BENCHMARK_AUTORUN
typedef struct {
  audio_speed_t speed;
  uint8_t volume;
  audio_filter_t filter;
  audio_eq_t eq;
} audio_benchmark_case_t;

typedef struct {
  uint32_t elapsed_ms;
  uint32_t rewinds;
  bool passed;
} audio_benchmark_result_t;

/* Both run in the Audio task. A case borrows its settings until it returns. */
void audio_benchmark_run_suite(void);
bool audio_benchmark_case_passed(const audio_benchmark_case_t *test);
audio_benchmark_result_t audio_run_benchmark_case(
    const char *filename, uint32_t expected_rate, uint32_t duration_ms,
    const audio_benchmark_case_t *test);
#endif

#define AUDIO_BENCHMARK_BEGIN(name) const uint32_t name = audio_benchmark_now()
#define AUDIO_BENCHMARK_END(metric, name, work)                                \
  audio_benchmark_record((metric), audio_benchmark_now() - (name), (work))

#define AUDIO_BENCHMARK_SD_BEGIN(name)                                         \
  const audio_benchmark_stamp_t name = audio_benchmark_stamp()
#define AUDIO_BENCHMARK_SD_END(metric, name)                                   \
  audio_benchmark_record_sd(metric, name)

#else

#define AUDIO_BENCHMARK_BEGIN(name) ((void)0)
#define AUDIO_BENCHMARK_END(metric, name, work) ((void)0)
#define AUDIO_BENCHMARK_SD_BEGIN(name) ((void)0)
#define AUDIO_BENCHMARK_SD_END(metric, name) ((void)0)

#endif
#endif
