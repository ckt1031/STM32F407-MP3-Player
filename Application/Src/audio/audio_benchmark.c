#ifdef AUDIO_BENCHMARK

#include "audio/audio_benchmark.h"
#include "audio/audio_output.h"
#include "FreeRTOS.h"
#include "app_util.h"
#include "console.h"
#include "storage.h"
#include "task.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#define HISTOGRAM_BUCKETS 64U
#define US_PER_SECOND 1000000U
#define US_PER_MS 1000U
#define RUNTIME_HZ 10000U
/* Main, Console, UI, Input, Storage, Audio, BLE, Idle and Timer service. */
#define TASK_SNAPSHOT_CAPACITY 9U
#ifdef AUDIO_BENCHMARK_AUTORUN
/* The F407 routes PLL48CLK to SDIO. PLLQ=7 with the 336 MHz VCO gives 48 MHz;
 * SDIO_CK is that clock divided by ClockDiv+2 unless bypass is enabled. */
#define SDIO_KERNEL_CLOCK_HZ 48000000U
#if defined(AUDIO_BENCHMARK_MATRIX_STRESS)
#define MEMORY_LOG_BYTES 10240U
#elif defined(AUDIO_BENCHMARK_MATRIX_SPEED)
#define MEMORY_LOG_BYTES 24576U
#else
#define MEMORY_LOG_BYTES 32768U
#endif
#endif
#ifndef AUDIO_BENCHMARK_DURATION_MS
#define AUDIO_BENCHMARK_DURATION_MS 45000U
#endif
#ifndef AUDIO_BENCHMARK_MATRIX_NAME
#define AUDIO_BENCHMARK_MATRIX_NAME "full"
#endif
#ifndef AUDIO_BENCHMARK_TASK_PROFILE_NAME
#define AUDIO_BENCHMARK_TASK_PROFILE_NAME "current"
#endif

extern SD_HandleTypeDef hsd;

typedef struct {
  TaskStatus_t tasks[TASK_SNAPSHOT_CAPACITY];
  UBaseType_t count;
  uint32_t total;
} task_snapshot_t;

static task_snapshot_t task_start;
static task_snapshot_t task_end;
static audio_benchmark_stamp_t runtime_epoch;
static uint32_t runtime_cycles_per_ms;
static uint32_t runtime_cycles_per_tick;
#ifdef AUDIO_BENCHMARK_AUTORUN
static char benchmark_memory_log[MEMORY_LOG_BYTES]
    __attribute__((section(".ccmram"), aligned(8), used));
static volatile uint32_t benchmark_memory_log_size
    __attribute__((section(".ccmram"), aligned(4), used));
static volatile uint32_t benchmark_memory_log_complete
    __attribute__((section(".ccmram"), aligned(4), used));
static bool benchmark_memory_log_active;

static uint32_t sdio_card_clock_hz(void) {
  if (hsd.Init.ClockBypass == SDIO_CLOCK_BYPASS_ENABLE) {
    return SDIO_KERNEL_CLOCK_HZ;
  }
  return SDIO_KERNEL_CLOCK_HZ / (2U + hsd.Init.ClockDiv);
}
#endif

void audio_benchmark_runtime_init(void) {
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  runtime_cycles_per_ms = SystemCoreClock / US_PER_MS;
  runtime_cycles_per_tick = SystemCoreClock / RUNTIME_HZ;
  runtime_epoch = audio_benchmark_stamp();
}

uint32_t audio_benchmark_runtime_counter(void) {
  const audio_benchmark_stamp_t now = audio_benchmark_stamp();
  const uint32_t low_cycles = now.cycles - runtime_epoch.cycles;
  const uint64_t approx_cycles =
      (uint64_t)(now.ms - runtime_epoch.ms) * runtime_cycles_per_ms;
  /* Use the HAL clock to identify the DWT wrap, then use DWT for timing.
   * The clock readings can differ by a tick around the TIM1 interrupt. */
  const int32_t correction = (int32_t)(low_cycles - (uint32_t)approx_cycles);
  return (uint32_t)(((int64_t)approx_cycles + correction) /
                    runtime_cycles_per_tick);
}

static void capture_tasks(task_snapshot_t *snapshot) {
  /* FreeRTOS 10.3.1 credits the calling task only when it switches out. */
  taskYIELD();
  snapshot->count = uxTaskGetSystemState(snapshot->tasks, TASK_SNAPSHOT_CAPACITY,
                                        &snapshot->total);
}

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
  capture_tasks(&task_start);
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

#ifdef AUDIO_BENCHMARK_AUTORUN
static uint32_t mean_us(const metric_t *data, uint32_t cycles_per_us) {
  const uint32_t count = data->count != 0U ? data->count : 1U;
  return (uint32_t)(data->total_cycles / ((uint64_t)count * cycles_per_us));
}

static void memory_log_begin(void) {
  benchmark_memory_log_size = 0U;
  benchmark_memory_log_complete = 0U;
  benchmark_memory_log_active = true;
}

static void memory_log_append(const char *format, ...)
    __attribute__((format(printf, 1, 2)));

static void memory_log_append(const char *format, ...) {
  if (!benchmark_memory_log_active) {
    return;
  }
  const uint32_t used = benchmark_memory_log_size;
  if (used >= sizeof(benchmark_memory_log) - 1U) {
    benchmark_memory_log_active = false;
    return;
  }
  va_list args;
  va_start(args, format);
  const int length =
      vsnprintf(benchmark_memory_log + used,
                sizeof(benchmark_memory_log) - used, format, args);
  va_end(args);
  if (length <= 0 ||
      (size_t)length >= sizeof(benchmark_memory_log) - used) {
    benchmark_memory_log_active = false;
    return;
  }
  benchmark_memory_log_size = used + (uint32_t)length;
}

static void memory_log_tasks(void) {
  static const char *const included[] = {
      "Audio", "UserInterface", "BLE", "Console", "Storage", "IDLE",
  };
  if (task_start.count == 0U || task_end.count == 0U ||
      task_end.total <= task_start.total) {
    memory_log_append("TASK unavailable\n");
    return;
  }
  const uint32_t window = task_end.total - task_start.total;
  uint64_t included_ticks = 0U;
  for (UBaseType_t i = 0U; i < task_end.count; ++i) {
    const TaskStatus_t *task = &task_end.tasks[i];
    if (task->eCurrentState == eDeleted) {
      continue;
    }
    for (UBaseType_t j = 0U; j < task_start.count; ++j) {
      const TaskStatus_t *start = &task_start.tasks[j];
      if (start->xTaskNumber != task->xTaskNumber) {
        continue;
      }
      const uint32_t ticks = task->ulRunTimeCounter - start->ulRunTimeCounter;
      const uint32_t share = (uint64_t)ticks * 10000U / window;
      const uint32_t stack_bytes =
          (uint32_t)task->usStackHighWaterMark * sizeof(StackType_t);
      for (size_t name = 0U; name < APP_ARRAY_COUNT(included); ++name) {
        if (strcmp(task->pcTaskName, included[name]) == 0) {
          memory_log_append("TASK %s cpu_x100=%" PRIu32
                            " stack_min=%" PRIu32 "\n",
                            task->pcTaskName, share, stack_bytes);
          included_ticks += ticks;
          break;
        }
      }
      break;
    }
  }
  const uint32_t other = window > included_ticks
                             ? (uint32_t)(((uint64_t)(window - included_ticks) *
                                           10000U) /
                                          window)
                             : 0U;
  memory_log_append("TASK Other cpu_x100=%" PRIu32 "\n", other);
}

static void memory_log_case(audio_state_t state) {
  if (!benchmark_memory_log_active) {
    return;
  }
  static const char *const state_names[] = {
      [AUDIO_STOPPED] = "stopped", [AUDIO_LOADING] = "loading",
      [AUDIO_PLAYING] = "playing", [AUDIO_PAUSED] = "paused",
      [AUDIO_FINISHED] = "eof",     [AUDIO_ERROR] = "error",
  };
  static const char *const filter_names[] = {"bypass", "low_pass",
                                             "high_pass"};
  const controls_t controls = run.control_samples != 0U ? run.first_controls
                                                        : run.last_controls;
  const metric_t *refill = &run.metrics[AUDIO_BENCH_REFILL];
  const metric_t *refill_max = refill;
  const metric_t *sd_read = &run.metrics[AUDIO_BENCH_SD_READ];
  const metric_t *decode = &run.metrics[AUDIO_BENCH_DECODE];
  const metric_t *dsp = &run.metrics[AUDIO_BENCH_DSP];
  const uint32_t refill_max_us =
      refill_max->max_cycles == 0U
          ? 0U
          : (uint32_t)((refill_max->max_cycles + run.cycles_per_us - 1U) /
                       run.cycles_per_us);
  const uint32_t sd_max_us =
      sd_read->max_cycles == 0U
          ? 0U
          : (uint32_t)((sd_read->max_cycles + run.cycles_per_us - 1U) /
                       run.cycles_per_us);
  const unsigned speed_percent[] = {
      [AUDIO_SPEED_0_5X] = 50U,  [AUDIO_SPEED_0_75X] = 75U,
      [AUDIO_SPEED_1_0X] = 100U, [AUDIO_SPEED_1_25X] = 125U,
      [AUDIO_SPEED_1_5X] = 150U, [AUDIO_SPEED_2_0X] = 200U,
#ifdef AUDIO_BENCHMARK_AUTORUN
      [AUDIO_BENCH_SPEED_2_5X] = 250U, [AUDIO_BENCH_SPEED_3_0X] = 300U,
      [AUDIO_BENCH_SPEED_4_0X] = 400U, [AUDIO_BENCH_SPEED_5_0X] = 500U,
      [AUDIO_BENCH_SPEED_6_0X] = 600U, [AUDIO_BENCH_SPEED_8_0X] = 800U,
      [AUDIO_BENCH_SPEED_10_0X] = 1000U,
      [AUDIO_BENCH_SPEED_12_0X] = 1200U,
      [AUDIO_BENCH_SPEED_16_0X] = 1600U,
#endif
  };
  memory_log_append(
      "CASE hz=%" PRIu32 " filter=%s speed_pct=%u volume=%u eq=%d:%d:%d"
      " state=%s half_frames=%u target_ms=%u"
      " refill_n=%" PRIu32 " refill_p50_us=%" PRIu32
      " refill_p95_us=%" PRIu32 " refill_p99_us=%" PRIu32
      " refill_max_us=%" PRIu32 " refill_mean_us=%" PRIu32
      " sd_p99_us=%" PRIu32 " sd_max_us=%" PRIu32 " sd_mean_us=%" PRIu32
      " decode_p99_us=%" PRIu32 " decode_mean_us=%" PRIu32
      " dsp_p99_us=%" PRIu32 " dsp_mean_us=%" PRIu32
      " pcm_cycles=%" PRIu32 " min_before=%" PRIu32
      " min_after=%" PRIu32 " controls=%" PRIu32 " changes=%" PRIu32
      " refill_rejected=%u dma_qf=%u dma_err=%u dma_timeout=%u"
      " copy_crossed=%" PRIu32 "\n",
      run.sample_rate, filter_names[controls.filter],
      speed_percent[controls.speed], (unsigned)controls.volume,
      (int)controls.eq.bass, (int)controls.eq.mid, (int)controls.eq.treble,
      state_names[state], AUDIO_OUTPUT_HALF_SAMPLES / 2U,
      AUDIO_BENCHMARK_DURATION_MS, refill->count,
      percentile_us(refill, formats[AUDIO_BENCH_REFILL].bucket_us, 50U,
                    refill_max_us),
      percentile_us(refill, formats[AUDIO_BENCH_REFILL].bucket_us, 95U,
                    refill_max_us),
      percentile_us(refill, formats[AUDIO_BENCH_REFILL].bucket_us, 99U,
                    refill_max_us),
      refill_max_us, mean_us(refill, run.cycles_per_us),
      percentile_us(sd_read, formats[AUDIO_BENCH_SD_READ].bucket_us, 99U,
                    sd_max_us),
      sd_max_us, mean_us(sd_read, run.cycles_per_us),
      percentile_us(decode, formats[AUDIO_BENCH_DECODE].bucket_us, 99U,
                    decode->max_cycles == 0U
                        ? 0U
                        : (uint32_t)((decode->max_cycles + run.cycles_per_us -
                                      1U) /
                                     run.cycles_per_us)),
      mean_us(decode, run.cycles_per_us),
      percentile_us(dsp, formats[AUDIO_BENCH_DSP].bucket_us, 99U,
                    dsp->max_cycles == 0U
                        ? 0U
                        : (uint32_t)((dsp->max_cycles + run.cycles_per_us - 1U) /
                                     run.cycles_per_us)),
      mean_us(dsp, run.cycles_per_us),
      dsp->work == 0U ? 0U
                      : (uint32_t)(dsp->total_cycles / dsp->work),
      run.min_halfwords_before, run.min_halfwords_after,
      run.control_samples, run.control_changes,
      atomic_load(&faults[AUDIO_BENCH_REFILL_REJECTED]),
      atomic_load(&faults[AUDIO_BENCH_DMA_QUEUE_FULL]),
      atomic_load(&faults[AUDIO_BENCH_DMA_ERROR]),
      atomic_load(&faults[AUDIO_BENCH_DMA_TIMEOUT]),
      run.copy_crossed_boundary);
  memory_log_tasks();
}
#endif

static void report_controls(const char *label, controls_t controls) {
  static const unsigned speed_percent[] = {
      [AUDIO_SPEED_0_5X] = 50U,  [AUDIO_SPEED_0_75X] = 75U,
      [AUDIO_SPEED_1_0X] = 100U, [AUDIO_SPEED_1_25X] = 125U,
      [AUDIO_SPEED_1_5X] = 150U, [AUDIO_SPEED_2_0X] = 200U,
#ifdef AUDIO_BENCHMARK_AUTORUN
      [AUDIO_BENCH_SPEED_2_5X] = 250U, [AUDIO_BENCH_SPEED_3_0X] = 300U,
      [AUDIO_BENCH_SPEED_4_0X] = 400U, [AUDIO_BENCH_SPEED_5_0X] = 500U,
      [AUDIO_BENCH_SPEED_6_0X] = 600U, [AUDIO_BENCH_SPEED_8_0X] = 800U,
      [AUDIO_BENCH_SPEED_10_0X] = 1000U,
      [AUDIO_BENCH_SPEED_12_0X] = 1200U,
      [AUDIO_BENCH_SPEED_16_0X] = 1600U,
#endif
  };
  static const char *const filters[AUDIO_FILTER_COUNT] = {"bypass", "low_pass",
                                                          "high_pass"};
  report(
      "AB controls=%s speed_pct=%u volume_pct=%u filter=%s eq_db=%d,%d,%d\r\n",
      label, speed_percent[controls.speed], (unsigned)controls.volume,
      filters[controls.filter], (int)controls.eq.bass, (int)controls.eq.mid,
      (int)controls.eq.treble);
}

static void report_tasks(void) {
  if (task_start.count == 0U || task_end.count == 0U ||
      task_end.total <= task_start.total) {
    report("AB task_stats=unavailable\r\n");
    return;
  }
  const uint32_t window = task_end.total - task_start.total;
  report("AB task_window_ticks=%" PRIu32 " task_clock_hz=%u\r\n", window,
         RUNTIME_HZ);
  for (UBaseType_t i = 0U; i < task_end.count; ++i) {
    const TaskStatus_t *task = &task_end.tasks[i];
    if (task->eCurrentState == eDeleted) {
      continue;
    }
    for (UBaseType_t j = 0U; j < task_start.count; ++j) {
      const TaskStatus_t *start = &task_start.tasks[j];
      if (start->xTaskNumber == task->xTaskNumber) {
        const uint32_t ticks = task->ulRunTimeCounter - start->ulRunTimeCounter;
        const uint32_t share = (uint64_t)ticks * 10000U / window;
        const uint32_t stack_bytes =
            (uint32_t)task->usStackHighWaterMark * sizeof(StackType_t);
        report("AB task=\"%s\" cpu_pct=%" PRIu32 ".%02" PRIu32
               " runtime_ticks=%" PRIu32 " stack_min_free_bytes=%" PRIu32 "\r\n",
               task->pcTaskName, share / 100U, share % 100U, ticks, stack_bytes);
        break;
      }
    }
  }
}

void audio_benchmark_finish(audio_state_t state) {
  if (!run.active) {
    return;
  }
  run.active = false;
  capture_tasks(&task_end);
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
  report_tasks();
  report("AB END\r\n");
#ifdef AUDIO_BENCHMARK_AUTORUN
  memory_log_case(state);
#endif
}

#ifdef AUDIO_BENCHMARK_AUTORUN
bool audio_benchmark_case_passed(const audio_benchmark_case_t *test) {
  const uint32_t refills = run.metrics[AUDIO_BENCH_REFILL].count;
  const controls_t applied = run.first_controls;
  if (refills == 0U || refills != run.metrics[AUDIO_BENCH_WAKE].count ||
      refills != run.control_samples || run.copy_crossed_boundary != 0U ||
      run.control_changes != 0U || applied.speed != test->speed ||
      applied.volume != test->volume || applied.filter != test->filter ||
      applied.eq.bass != test->eq.bass || applied.eq.mid != test->eq.mid ||
      applied.eq.treble != test->eq.treble) {
    return false;
  }
  for (size_t i = 0U; i < AUDIO_BENCH_FAULT_COUNT; ++i) {
    if (atomic_load(&faults[i]) != 0U) {
      return false;
    }
  }
  return true;
}

void audio_benchmark_run_suite(void) {
  typedef struct {
    const char *name;
    audio_filter_t filter;
    audio_eq_t eq;
  } benchmark_profile_t;
  static const struct {
    const char *filename;
    uint32_t rate;
  } tracks[] = {
      {"Stardew Valley OST - Stardew Valley Overture.mp3", 48000U},
      {"Wiz Khalifa - See You Again.mp3", 44100U},
  };
#if defined(AUDIO_BENCHMARK_MATRIX_STRESS)
  static const benchmark_profile_t profiles[] = {
      {"hpf_eq", AUDIO_FILTER_HIGH_PASS, {6, -6, 12}},
  };
  static const audio_speed_t speeds[] = {
      AUDIO_SPEED_1_0X,
      AUDIO_SPEED_2_0X,
  };
#elif defined(AUDIO_BENCHMARK_MATRIX_SPEED)
  static const benchmark_profile_t profiles[] = {
      {"hpf_eq", AUDIO_FILTER_HIGH_PASS, {6, -6, 12}},
  };
  static const audio_speed_t speeds[] = {
      AUDIO_SPEED_2_0X,       AUDIO_BENCH_SPEED_2_5X,
      AUDIO_BENCH_SPEED_3_0X, AUDIO_BENCH_SPEED_4_0X,
      AUDIO_BENCH_SPEED_5_0X, AUDIO_BENCH_SPEED_6_0X,
      AUDIO_BENCH_SPEED_8_0X, AUDIO_BENCH_SPEED_10_0X,
      AUDIO_BENCH_SPEED_12_0X, AUDIO_BENCH_SPEED_16_0X,
  };
#else
  static const benchmark_profile_t profiles[] = {
      {"hpf_flat", AUDIO_FILTER_HIGH_PASS, {0, 0, 0}},
      {"bypass_flat", AUDIO_FILTER_BYPASS, {0, 0, 0}},
      {"bypass_eq", AUDIO_FILTER_BYPASS, {6, -6, 12}},
      {"hpf_eq", AUDIO_FILTER_HIGH_PASS, {6, -6, 12}},
  };
  static const audio_speed_t speeds[] = {
      AUDIO_SPEED_0_5X,
      AUDIO_SPEED_1_0X,
      AUDIO_SPEED_1_5X,
      AUDIO_SPEED_2_0X,
  };
#endif
  const uint32_t duration_ms = AUDIO_BENCHMARK_DURATION_MS;
  const unsigned cases =
      (unsigned)(APP_ARRAY_COUNT(profiles) * APP_ARRAY_COUNT(speeds) *
                 APP_ARRAY_COUNT(tracks));
  unsigned number = 0U;
  unsigned failed = 0U;
  /* Give the UI time to initialize before the first measured playback. */
  (void)osDelay(APP_MS_TO_TICKS(1000U));
  memory_log_begin();
  memory_log_append(
      "LOG v=1 matrix=%s task_profile=%s duration_ms=%" PRIu32
      " half_frames=%u cases=%u sdio_div=%" PRIu32 " sdio_hz=%" PRIu32 "\n",
      AUDIO_BENCHMARK_MATRIX_NAME, AUDIO_BENCHMARK_TASK_PROFILE_NAME,
      duration_ms, AUDIO_OUTPUT_HALF_SAMPLES / 2U, cases, hsd.Init.ClockDiv,
      sdio_card_clock_hz());
  report("AB SUITE BEGIN cases=%u duration_ms=%" PRIu32
         " speaker=off sdio_clock_div=%" PRIu32 " sdio_clock_hz=%" PRIu32
         "\r\n",
         cases, duration_ms, hsd.Init.ClockDiv, sdio_card_clock_hz());
  for (size_t profile = 0U; profile < APP_ARRAY_COUNT(profiles); ++profile) {
    for (size_t speed = 0U; speed < APP_ARRAY_COUNT(speeds); ++speed) {
      for (size_t track = 0U; track < APP_ARRAY_COUNT(tracks); ++track) {
        const audio_benchmark_case_t test = {
            speeds[speed], AUDIO_DEFAULT_VOLUME, profiles[profile].filter,
            profiles[profile].eq};
        ++number;
        report("AB CASE BEGIN case=%u profile=%s expected_hz=%" PRIu32
               " target_ms=%" PRIu32 " track=%s\r\n",
               number, profiles[profile].name, tracks[track].rate, duration_ms,
               tracks[track].filename);
        report_controls("expected",
                        (controls_t){test.volume, test.speed, test.filter,
                                     test.eq});
        const audio_benchmark_result_t result = audio_run_benchmark_case(
            tracks[track].filename, tracks[track].rate, duration_ms, &test);
        if (!result.passed) {
          ++failed;
        }
        report("AB CASE END case=%u profile=%s expected_hz=%" PRIu32
               " result=%s elapsed_ms=%" PRIu32 " rewinds=%" PRIu32 "\r\n",
               number, profiles[profile].name, tracks[track].rate,
               result.passed ? "pass" : "fail", result.elapsed_ms,
               result.rewinds);
        memory_log_append(
            "CASE_END profile=%s result=%s elapsed_ms=%" PRIu32
            " rewinds=%" PRIu32 "\n",
            profiles[profile].name, result.passed ? "pass" : "fail",
            result.elapsed_ms, result.rewinds);
      }
    }
  }
  report("AB SUITE END passed=%u failed=%u\r\n", cases - failed, failed);
  memory_log_append("SUITE passed=%u failed=%u\n", cases - failed, failed);
  benchmark_memory_log_active = false;
  benchmark_memory_log_complete = 1U;
}
#endif

#endif
