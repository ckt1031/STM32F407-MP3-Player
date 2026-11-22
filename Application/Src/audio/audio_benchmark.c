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

static void report_controls(const char *label, controls_t controls) {
  static const unsigned speed_percent[] = {
      [AUDIO_SPEED_0_5X] = 50U,  [AUDIO_SPEED_0_75X] = 75U,
      [AUDIO_SPEED_1_0X] = 100U, [AUDIO_SPEED_1_25X] = 125U,
      [AUDIO_SPEED_1_5X] = 150U, [AUDIO_SPEED_2_0X] = 200U,
#ifdef AUDIO_BENCHMARK_AUTORUN
      [AUDIO_BENCH_SPEED_2_5X] = 250U, [AUDIO_BENCH_SPEED_3_0X] = 300U,
      [AUDIO_BENCH_SPEED_4_0X] = 400U, [AUDIO_BENCH_SPEED_5_0X] = 500U,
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
}

#ifdef AUDIO_BENCHMARK_AUTORUN
bool audio_benchmark_case_passed(const audio_benchmark_case_t *test) {
  const uint32_t refills = run.metrics[AUDIO_BENCH_REFILL].count;
  const controls_t applied = run.first_controls;
  if (refills == 0U || refills != run.metrics[AUDIO_BENCH_WAKE].count ||
      refills != run.control_samples || run.copy_crossed_boundary != 0U ||
      run.control_changes != 0U || applied.speed != AUDIO_SPEED_2_0X ||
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
  static const struct {
    const char *filename;
    uint32_t rate;
  } tracks[] = {
      {"Stardew Valley OST - Stardew Valley Overture.mp3", 48000U},
      {"Wiz Khalifa - See You Again.mp3", 44100U},
      {"Avicii - Waiting For Love.mp3", 48000U},
      {"Crab Rave - Noisestorm.mp3", 48000U},
      {"Eine Kleine Nachtmusik - Mozart.mp3", 48000U},
      {"Fantasia on Greensleeves.mp3", 48000U},
      {"Hatsune Miku - Hazy Moon.mp3", 48000U},
      {"MIMI - Until you hug yourself.mp3", 44100U},
      {"Rick Astley - Never Gonna Give You Up.mp3", 48000U},
      {"The Weeknd - Blinding Lights.mp3", 48000U},
  };
  static const audio_benchmark_case_t settings[] = {
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_HIGH_PASS, {6, -6, 12}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_BYPASS, {6, -6, 12}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_LOW_PASS, {6, -6, 12}},
      {0U, AUDIO_FILTER_HIGH_PASS, {6, -6, 12}},
      {100U, AUDIO_FILTER_HIGH_PASS, {6, -6, 12}},
      {AUDIO_MAX_VOLUME, AUDIO_FILTER_HIGH_PASS, {6, -6, 12}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_HIGH_PASS, {0, 0, 0}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_HIGH_PASS, {AUDIO_EQ_GAIN_MIN_DB, 0, 0}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_HIGH_PASS, {AUDIO_EQ_GAIN_MAX_DB, 0, 0}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_HIGH_PASS, {0, AUDIO_EQ_GAIN_MIN_DB, 0}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_HIGH_PASS, {0, AUDIO_EQ_GAIN_MAX_DB, 0}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_HIGH_PASS, {0, 0, AUDIO_EQ_GAIN_MIN_DB}},
      {AUDIO_DEFAULT_VOLUME, AUDIO_FILTER_HIGH_PASS, {0, 0, AUDIO_EQ_GAIN_MAX_DB}},
  };
  const uint32_t baseline_ms = 180000U;
  const uint32_t sweep_ms = 60000U;
  const size_t sweep_tracks = 2U;
  const unsigned cases = (unsigned)(APP_ARRAY_COUNT(tracks) +
                                    (APP_ARRAY_COUNT(settings) - 1U) *
                                        sweep_tracks);
  unsigned number = 0U;
  unsigned failed = 0U;
  /* Give the UI time to initialize before the first measured playback. */
  (void)osDelay(APP_MS_TO_TICKS(1000U));
  report("AB SUITE BEGIN cases=%u speed_pct=200 speaker=off\r\n", cases);
  for (size_t i = 0U; i < APP_ARRAY_COUNT(settings); ++i) {
    const bool baseline = i == 0U;
    const char *phase = baseline ? "baseline" : "sweep";
    const size_t track_count = baseline ? APP_ARRAY_COUNT(tracks) : sweep_tracks;
    const uint32_t duration_ms = baseline ? baseline_ms : sweep_ms;
    const audio_benchmark_case_t *test = &settings[i];
    for (size_t track = 0U; track < track_count; ++track) {
      ++number;
      report("AB CASE BEGIN case=%u phase=%s expected_hz=%" PRIu32
             " target_ms=%" PRIu32 " track=%s\r\n",
             number, phase, tracks[track].rate, duration_ms, tracks[track].filename);
      report_controls("expected",
                      (controls_t){test->volume, AUDIO_SPEED_2_0X, test->filter,
                                   test->eq});
      const audio_benchmark_result_t result = audio_run_benchmark_case(
          tracks[track].filename, tracks[track].rate, duration_ms, test);
      if (!result.passed) {
        ++failed;
      }
      report("AB CASE END case=%u phase=%s expected_hz=%" PRIu32
             " result=%s elapsed_ms=%" PRIu32 " rewinds=%" PRIu32 "\r\n",
             number, phase, tracks[track].rate,
             result.passed ? "pass" : "fail", result.elapsed_ms,
             result.rewinds);
    }
    if (baseline) {
      report("AB BASELINE END passed=%u failed=%u\r\n", number - failed,
             failed);
    }
  }
  report("AB SUITE END passed=%u failed=%u\r\n", cases - failed, failed);
}
#endif

#endif
