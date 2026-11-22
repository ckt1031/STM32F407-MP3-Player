#ifdef AUDIO_BENCHMARK

#include "audio/audio_benchmark.h"
#include "audio/audio_output.h"
#include "console.h"
#include "storage.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#define HISTOGRAM_BUCKETS 64U
#define US_PER_SECOND 1000000U
#define US_PER_MS 1000U

typedef struct {
  const char *name;
  uint32_t bucket_us;
} metric_format_t;

static const metric_format_t formats[AUDIO_BENCH_METRIC_COUNT] = {
    [AUDIO_BENCH_WAKE] = {"dma_to_task", 50U},
    [AUDIO_BENCH_READY] = {"dma_to_staged", 1000U},
    [AUDIO_BENCH_REFILL] = {"dma_to_copy_done", 1000U},
    [AUDIO_BENCH_COPY] = {"pcm_copy", 10U},
    [AUDIO_BENCH_SD_LOCK] = {"sd_mutex_wait", 250U},
    [AUDIO_BENCH_SD_READ] = {"fatfs_read", 500U},
    [AUDIO_BENCH_DECODE] = {"mp3_decode", 100U},
    [AUDIO_BENCH_DSP] = {"pcm_pipeline", 100U},
};

typedef struct {
  uint32_t buckets[HISTOGRAM_BUCKETS];
  uint32_t count;
  uint64_t max_cycles;
  uint64_t total_cycles;
  uint64_t work;
} metric_t;

typedef struct {
  uint8_t volume;
  audio_speed_t speed;
  audio_filter_t filter;
  audio_eq_t eq;
} controls_t;

static struct {
  metric_t metrics[AUDIO_BENCH_METRIC_COUNT];
  char filename[STORAGE_NAME_SIZE];
  controls_t first_controls;
  controls_t last_controls;
  uint32_t control_samples;
  uint32_t control_changes;
  uint32_t sample_rate;
  uint32_t cycles_per_us;
  audio_benchmark_stamp_t completion;
  uint32_t min_halfwords_before;
  uint32_t min_halfwords_after;
  uint32_t copy_crossed_boundary;
  bool active;
} run;

_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "ISR counters must be lock-free");
static atomic_uint faults[AUDIO_BENCH_FAULT_COUNT];

void audio_benchmark_start(const char *filename, uint32_t sample_rate) {
  memset(&run, 0, sizeof(run));
  strcpy(run.filename, filename);
  run.sample_rate = sample_rate;
  run.cycles_per_us = SystemCoreClock / US_PER_SECOND;
  run.min_halfwords_before = UINT32_MAX;
  run.min_halfwords_after = UINT32_MAX;
  for (size_t i = 0U; i < AUDIO_BENCH_FAULT_COUNT; ++i) {
    atomic_store_explicit(&faults[i], 0U, memory_order_relaxed);
  }
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  run.active = true;
}

void audio_benchmark_controls(uint8_t volume, audio_speed_t speed,
                              audio_filter_t filter, audio_eq_t eq) {
  if (!run.active) {
    return;
  }
  if (run.control_samples == 0U) {
    run.first_controls = (controls_t){volume, speed, filter, eq};
  } else if (volume != run.last_controls.volume ||
             speed != run.last_controls.speed ||
             filter != run.last_controls.filter ||
             eq.bass != run.last_controls.eq.bass ||
             eq.mid != run.last_controls.eq.mid ||
             eq.treble != run.last_controls.eq.treble) {
    ++run.control_changes;
  }
  run.last_controls = (controls_t){volume, speed, filter, eq};
  ++run.control_samples;
}

void audio_benchmark_record(audio_benchmark_metric_t metric, uint64_t cycles,
                            size_t work) {
  if (!run.active) {
    return;
  }
  metric_t *data = &run.metrics[metric];
  const uint32_t bucket =
      cycles > UINT32_MAX
          ? HISTOGRAM_BUCKETS - 1U
          : (uint32_t)cycles / (run.cycles_per_us * formats[metric].bucket_us);
  ++data->buckets[bucket < HISTOGRAM_BUCKETS ? bucket : HISTOGRAM_BUCKETS - 1U];
  ++data->count;
  data->total_cycles += cycles;
  data->work += work;
  if (cycles > data->max_cycles) {
    data->max_cycles = cycles;
  }
}

/* The SD driver can block longer than one DWT wrap. Use the HAL millisecond
 * clock for intervals close to or beyond that limit. */
static uint64_t elapsed_cycles(audio_benchmark_stamp_t start,
                               audio_benchmark_stamp_t end) {
  const uint32_t ms = end.ms - start.ms;
  const uint32_t cycles_per_ms = run.cycles_per_us * US_PER_MS;
  if (ms >= UINT32_MAX / cycles_per_ms) {
    return (uint64_t)ms * cycles_per_ms;
  }
  return end.cycles - start.cycles;
}

void audio_benchmark_record_sd(audio_benchmark_metric_t metric,
                               audio_benchmark_stamp_t start) {
  if (run.active) {
    audio_benchmark_record(metric,
                           elapsed_cycles(start, audio_benchmark_stamp()), 0U);
  }
}

void audio_benchmark_wake(audio_benchmark_stamp_t completion) {
  run.completion = completion;
  audio_benchmark_record(AUDIO_BENCH_WAKE,
                         elapsed_cycles(completion, audio_benchmark_stamp()),
                         0U);
}

void audio_benchmark_ready(audio_benchmark_stamp_t ready) {
  audio_benchmark_record(AUDIO_BENCH_READY,
                         elapsed_cycles(run.completion, ready), 0U);
}

void audio_benchmark_copied(uint32_t start, audio_benchmark_stamp_t end,
                            uint32_t before, uint32_t after) {
  audio_benchmark_record(AUDIO_BENCH_COPY, end.cycles - start, 0U);
  audio_benchmark_record(AUDIO_BENCH_REFILL,
                         elapsed_cycles(run.completion, end), 0U);
  if (before < run.min_halfwords_before) {
    run.min_halfwords_before = before;
  }
  if (after < run.min_halfwords_after) {
    run.min_halfwords_after = after;
  }
  if (after == 0U) {
    ++run.copy_crossed_boundary;
  }
}

void audio_benchmark_fault(audio_benchmark_fault_t fault) {
  atomic_fetch_add_explicit(&faults[fault], 1U, memory_order_relaxed);
}

static void report(const char *format, ...)
    __attribute__((format(printf, 1, 2)));

static void report(const char *format, ...) {
  char line[STORAGE_NAME_SIZE + 64U];
  va_list args;
  va_start(args, format);
  int length = vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  if (length > 0 && (size_t)length < sizeof(line)) {
    console_write_benchmark(line, (size_t)length);
  }
}

/* A percentile is an upper bound from the histogram, capped by the maximum.
 * The final bucket includes every value beyond the histogram range. */
static uint32_t percentile_us(const metric_t *data, uint32_t width_us,
                              uint32_t percent, uint32_t max_us) {
  uint32_t rank = data->count - (uint64_t)data->count * (100U - percent) / 100U;
  uint32_t cumulative = 0U;
  for (uint32_t i = 0U; i < HISTOGRAM_BUCKETS - 1U; ++i) {
    cumulative += data->buckets[i];
    if (cumulative >= rank) {
      const uint32_t upper = (i + 1U) * width_us;
      return upper < max_us ? upper : max_us;
    }
  }
  return max_us;
}

static void report_controls(const char *label, controls_t controls) {
  static const unsigned speed_percent[AUDIO_SPEED_COUNT] = {
      [AUDIO_SPEED_0_5X] = 50U,  [AUDIO_SPEED_0_75X] = 75U,
      [AUDIO_SPEED_1_0X] = 100U, [AUDIO_SPEED_1_25X] = 125U,
      [AUDIO_SPEED_1_5X] = 150U, [AUDIO_SPEED_2_0X] = 200U,
  };
  static const char *const filters[AUDIO_FILTER_COUNT] = {"bypass", "low_pass",
                                                          "high_pass"};
  report(
      "AB controls=%s speed_pct=%u volume_pct=%u filter=%s eq_db=%d,%d,%d\r\n",
      label, speed_percent[controls.speed], (unsigned)controls.volume,
      filters[controls.filter], (int)controls.eq.bass, (int)controls.eq.mid,
      (int)controls.eq.treble);
}

void audio_benchmark_finish(audio_state_t state) {
  if (!run.active) {
    return;
  }
  run.active = false;
  const char *result = "stopped";
  if (state == AUDIO_FINISHED) {
    result = "eof";
  } else if (state == AUDIO_ERROR) {
    result = "error";
  }
  report("AB BEGIN v=1 result=%s track_hz=%" PRIu32 " half_frames=%u"
         " touch_timeout_ms=%u cpu_hz=%" PRIu32 "\r\n",
         result, run.sample_rate, AUDIO_OUTPUT_HALF_SAMPLES / 2U,
         UI_TOUCH_PERIOD_MS, SystemCoreClock);
  report("AB track=%s\r\n", run.filename);
  if (run.control_samples != 0U) {
    report_controls("first", run.first_controls);
    report_controls("last", run.last_controls);
  }
  report("AB control_changes=%" PRIu32 " refill_rejected=%u dma_queue_full=%u"
         " dma_errors=%u dma_timeouts=%u copy_crossed=%" PRIu32 "\r\n",
         run.control_changes, atomic_load(&faults[AUDIO_BENCH_REFILL_REJECTED]),
         atomic_load(&faults[AUDIO_BENCH_DMA_QUEUE_FULL]),
         atomic_load(&faults[AUDIO_BENCH_DMA_ERROR]),
         atomic_load(&faults[AUDIO_BENCH_DMA_TIMEOUT]),
         run.copy_crossed_boundary);
  if (run.metrics[AUDIO_BENCH_REFILL].count != 0U) {
    report("AB min_before_copy_halfwords=%" PRIu32
           " min_after_copy_halfwords=%" PRIu32 "\r\n",
           run.min_halfwords_before, run.min_halfwords_after);
  }
  for (size_t i = 0U; i < AUDIO_BENCH_METRIC_COUNT; ++i) {
    const metric_t *data = &run.metrics[i];
    if (data->count == 0U) {
      continue;
    }
    const uint32_t width = formats[i].bucket_us;
    const uint32_t max_us =
        (data->max_cycles + (uint64_t)run.cycles_per_us - 1U) /
        run.cycles_per_us;
    const uint32_t mean_us =
        data->total_cycles / ((uint64_t)data->count * run.cycles_per_us);
    const uint32_t cycles_per_unit =
        data->work == 0U ? 0U : data->total_cycles / data->work;
    report("AB metric=%s n=%" PRIu32 " p50_le_us=%" PRIu32 " p95_le_us=%" PRIu32
           " p99_le_us=%" PRIu32 " max_us=%" PRIu32 " mean_us=%" PRIu32
           " cycles_per_output_frame=%" PRIu32 "\r\n",
           formats[i].name, data->count,
           percentile_us(data, width, 50U, max_us),
           percentile_us(data, width, 95U, max_us),
           percentile_us(data, width, 99U, max_us), max_us, mean_us,
           cycles_per_unit);
  }
  report("AB END\r\n");
}

#endif
