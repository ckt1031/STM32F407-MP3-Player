#include "audio/audio_perf.h"
#include "audio/audio_output.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "queue.h"
#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <string.h>

#define PERF_QUEUE_DEPTH 2U
#define PERF_WINDOW_MS 1000U

static osMessageQueueId_t snapshots;
static StaticQueue_t queue_control;
static _Alignas(8) uint8_t
    queue_storage[PERF_QUEUE_DEPTH * sizeof(audio_perf_snapshot_t)];
static uint32_t window_start_ms;
static uint32_t half_cycle_budget;
static uint32_t stage_cycles[AUDIO_PERF_STAGE_COUNT];
static uint32_t half_cycles;
static uint32_t half_count;
static bool active;

static void publish(uint32_t elapsed_ms);

uint32_t audio_perf_now(void) { return DWT->CYCCNT; }

bool audio_perf_init(void) {
  const osMessageQueueAttr_t attributes = {
      .cb_mem = &queue_control,
      .cb_size = sizeof(queue_control),
      .mq_mem = queue_storage,
      .mq_size = sizeof(queue_storage),
  };
  snapshots = osMessageQueueNew(PERF_QUEUE_DEPTH, sizeof(audio_perf_snapshot_t),
                                &attributes);
  if (snapshots == NULL) {
    return false;
  }

  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  return true;
}

static void reset_window(void) {
  window_start_ms = HAL_GetTick();
  memset(stage_cycles, 0, sizeof(stage_cycles));
  half_cycles = 0U;
  half_count = 0U;
}

void audio_perf_start(uint32_t sample_rate) {
  half_cycle_budget = (uint32_t)(((uint64_t)SystemCoreClock *
                                  (AUDIO_OUTPUT_HALF_SAMPLES / 2U)) /
                                 sample_rate);
  active = true;
  reset_window();
  publish(0U);
}

void audio_perf_record(audio_perf_stage_t stage, uint32_t cycles) {
  if (!active || (unsigned)stage >= AUDIO_PERF_STAGE_COUNT) {
    return;
  }
  const uint32_t remaining = UINT32_MAX - stage_cycles[stage];
  stage_cycles[stage] += cycles < remaining ? cycles : remaining;
}

void audio_perf_record_half(uint32_t cycles) {
  if (!active) {
    return;
  }
  const uint32_t remaining = UINT32_MAX - half_cycles;
  half_cycles += cycles < remaining ? cycles : remaining;
  ++half_count;
}

static void publish(uint32_t elapsed_ms) {
  audio_perf_snapshot_t snapshot = {
      .window_ms = elapsed_ms,
      .half_cycle_budget = half_cycle_budget,
      .half_cycles = half_cycles,
      .half_count = half_count,
  };
  for (size_t stage = 0U; stage < AUDIO_PERF_STAGE_COUNT; ++stage) {
    snapshot.cycles[stage] = stage_cycles[stage];
  }

  if (osMessageQueuePut(snapshots, &snapshot, 0U, 0U) != osOK) {
    audio_perf_snapshot_t discarded;
    (void)osMessageQueueGet(snapshots, &discarded, NULL, 0U);
    (void)osMessageQueuePut(snapshots, &snapshot, 0U, 0U);
  }
}

void audio_perf_service(void) {
  if (!active) {
    return;
  }
  const uint32_t elapsed_ms = HAL_GetTick() - window_start_ms;
  if (elapsed_ms < PERF_WINDOW_MS) {
    return;
  }
  publish(elapsed_ms);
  reset_window();
}

void audio_perf_finish(void) {
  if (!active) {
    return;
  }
  uint32_t elapsed_ms = HAL_GetTick() - window_start_ms;
  if (elapsed_ms == 0U) {
    elapsed_ms = 1U;
  }
  publish(elapsed_ms);
  active = false;
}

bool audio_perf_read(audio_perf_snapshot_t *snapshot) {
  bool updated = false;
  audio_perf_snapshot_t newest;
  while (osMessageQueueGet(snapshots, &newest, NULL, 0U) == osOK) {
    *snapshot = newest;
    updated = true;
  }
  return updated;
}
