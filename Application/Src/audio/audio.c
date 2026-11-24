#include "audio/audio.h"
#include "audio/audio_benchmark.h"
#include "audio/audio_duration.h"
#include "audio/audio_output.h"
#include "audio/audio_pcm_pipeline.h"

#include "app_util.h"
#include "cmsis_os2.h"
#include "mp3_decoder.h"
#include "storage.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

/* CCM is CPU-only and startup does not clear it. Initialize the decoder and
 * all lengths explicitly for each track. Only initialized bytes are consumed.
 * The PCM buffer holds one complete mono or interleaved stereo MP3 frame. */
#ifndef AUDIO_CPU_RAM
#define AUDIO_CPU_RAM __attribute__((section(".ccmram"), aligned(8)))
#endif
#define AUDIO_INPUT_BYTES 4096U
#define AUDIO_SYNC_TAIL_BYTES                                                  \
  1536U /* One maximum standard MP3 frame + header. */
#define AUDIO_COMMAND_CAPACITY 4U
#define AUDIO_EVENT_WAIT_MS 10U
#define AUDIO_DMA_TIMEOUT_MS 200U
#define AUDIO_EQ_STORAGE_BIAS 12U

static AUDIO_CPU_RAM mp3dec_t decoder;
static AUDIO_CPU_RAM uint8_t input[AUDIO_INPUT_BYTES];
static AUDIO_CPU_RAM mp3d_sample_t decoded[MINIMP3_MAX_SAMPLES_PER_FRAME];
/* I2S DMA requires main SRAM, never CCM. */
static int16_t output[2][AUDIO_OUTPUT_HALF_SAMPLES];
/* Staging and DSP state are CPU-only. The stage buffer is fully overwritten
 * before each refill, and the pipeline is reset for each track. */
static AUDIO_CPU_RAM int16_t staged[AUDIO_OUTPUT_HALF_SAMPLES];
static AUDIO_CPU_RAM audio_pcm_pipeline_t postprocess;
static size_t input_size;
static size_t decoded_frames;
static uint8_t decoded_channels;
static uint32_t sample_rate;
static uint64_t track_bytes;
static uint64_t decoded_source_frames;
static uint32_t half_position_seconds[2];
static bool input_eof;
static bool half_eof[2];
static uint32_t last_dma_tick;

static atomic_int state = AUDIO_STOPPED;
static atomic_uint position_seconds;
static atomic_uint duration_seconds;
static atomic_uint volume = AUDIO_DEFAULT_VOLUME;
#if defined(AUDIO_BENCHMARK_AUTORUN) || defined(AUDIO_BENCHMARK_INTEGRATION)
static atomic_bool speaker_enabled = false;
#else
static atomic_bool speaker_enabled = true;
#endif
#ifdef AUDIO_BENCHMARK_AUTORUN
static atomic_bool benchmark_running = true;
/* Only the Audio task reads or changes these case settings. */
static struct {
  const audio_benchmark_case_t *test;
  uint32_t expected_rate;
  uint32_t rewinds;
} benchmark;
#endif
static atomic_int speed = AUDIO_SPEED_1_0X;
static atomic_int filter = AUDIO_FILTER_BYPASS;
/* Store all three gains together so the Audio task reads one EQ setting. */
static atomic_uint equalizer = AUDIO_EQ_STORAGE_BIAS |
                               (AUDIO_EQ_STORAGE_BIAS << 8U) |
                               (AUDIO_EQ_STORAGE_BIAS << 16U);
static osMessageQueueId_t commands;

typedef enum {
  AUDIO_COMMAND_PLAY,
  AUDIO_COMMAND_TOGGLE,
  AUDIO_COMMAND_STOP,
  AUDIO_COMMAND_RESUME,
  AUDIO_COMMAND_PAUSE,
  AUDIO_COMMAND_SPEAKER
} audio_command_type_t;
typedef struct {
  audio_command_type_t type;
  bool speaker_enabled;
  char filename[STORAGE_NAME_SIZE];
} audio_command_t;

static bool audio_send_command(const audio_command_t *command) {
#ifdef AUDIO_BENCHMARK_AUTORUN
  if (atomic_load(&benchmark_running)) {
    return false;
  }
#endif
  return osMessageQueuePut(commands, command, 0U, 0U) == osOK;
}

bool audio_init(void) {
  commands =
      osMessageQueueNew(AUDIO_COMMAND_CAPACITY, sizeof(audio_command_t), NULL);
  return commands != NULL && audio_output_init();
}

audio_state_t audio_get_state(void) {
  return (audio_state_t)atomic_load(&state);
}

uint32_t audio_get_position_seconds(void) {
  return atomic_load(&position_seconds);
}

uint32_t audio_get_duration_seconds(void) {
  return atomic_load(&duration_seconds);
}

uint8_t audio_get_volume(void) { return (uint8_t)atomic_load(&volume); }

void audio_set_volume(uint8_t value) { atomic_store(&volume, value); }

bool audio_set_speaker_enabled(bool enabled) {
#if defined(AUDIO_BENCHMARK_AUTORUN) || defined(AUDIO_BENCHMARK_INTEGRATION)
  /* Silent benchmark builds keep the amplifier in shutdown. */
  return !enabled;
#else
  const audio_command_t command = {
      .type = AUDIO_COMMAND_SPEAKER,
      .speaker_enabled = enabled,
  };
  if (!audio_send_command(&command)) {
    return false;
  }
  atomic_store(&speaker_enabled, enabled);
  return true;
#endif
}

bool audio_get_speaker_enabled(void) { return atomic_load(&speaker_enabled); }

audio_speed_t audio_get_speed(void) {
  return (audio_speed_t)atomic_load(&speed);
}

void audio_set_speed(audio_speed_t value) {
  if ((unsigned)value < AUDIO_SPEED_COUNT) {
    atomic_store(&speed, value);
  }
}

audio_filter_t audio_get_filter(void) {
  return (audio_filter_t)atomic_load(&filter);
}

void audio_set_filter(audio_filter_t value) {
  if ((unsigned)value < AUDIO_FILTER_COUNT) {
    atomic_store(&filter, value);
  }
}

audio_eq_t audio_get_eq(void) {
  uint32_t value = atomic_load(&equalizer);
  return (audio_eq_t){
      .bass =
          (int8_t)((int32_t)(value & 0xFFU) - (int32_t)AUDIO_EQ_STORAGE_BIAS),
      .mid = (int8_t)((int32_t)((value >> 8U) & 0xFFU) -
                      (int32_t)AUDIO_EQ_STORAGE_BIAS),
      .treble = (int8_t)((int32_t)((value >> 16U) & 0xFFU) -
                         (int32_t)AUDIO_EQ_STORAGE_BIAS),
  };
}

bool audio_set_eq(audio_eq_t value) {
  if (value.bass < AUDIO_EQ_GAIN_MIN_DB || value.bass > AUDIO_EQ_GAIN_MAX_DB ||
      value.mid < AUDIO_EQ_GAIN_MIN_DB || value.mid > AUDIO_EQ_GAIN_MAX_DB ||
      value.treble < AUDIO_EQ_GAIN_MIN_DB ||
      value.treble > AUDIO_EQ_GAIN_MAX_DB) {
    return false;
  }
  uint32_t packed = (uint32_t)(value.bass + AUDIO_EQ_STORAGE_BIAS) |
                    ((uint32_t)(value.mid + AUDIO_EQ_STORAGE_BIAS) << 8U) |
                    ((uint32_t)(value.treble + AUDIO_EQ_STORAGE_BIAS) << 16U);
  atomic_store(&equalizer, packed);
  return true;
}

static size_t audio_filename_length(const char *filename) {
  const size_t length = strlen(filename);
  if (length == 0U || length >= STORAGE_NAME_SIZE ||
      strpbrk(filename, "/\\") != NULL) {
    return 0U;
  }
  return length;
}

bool audio_play(const char *filename) {
  const size_t length = audio_filename_length(filename);
  if (length == 0U) {
    return false;
  }
  audio_command_t command = {.type = AUDIO_COMMAND_PLAY};
  memcpy(command.filename, filename, length + 1U);
  return audio_send_command(&command);
}

bool audio_toggle_pause(void) {
  const audio_command_t command = {.type = AUDIO_COMMAND_TOGGLE};
  return audio_send_command(&command);
}

bool audio_set_playing(bool playing, const char *filename) {
  audio_command_t command = {.type = playing ? AUDIO_COMMAND_RESUME
                                             : AUDIO_COMMAND_PAUSE};
  if (playing) {
    const size_t length = audio_filename_length(filename);
    if (length == 0U) {
      return false;
    }
    memcpy(command.filename, filename, length + 1U);
  }
  return audio_send_command(&command);
}

bool audio_stop(void) {
  const audio_command_t command = {.type = AUDIO_COMMAND_STOP};
  return audio_send_command(&command);
}

/* Storage supplies bytes; this module owns the decoder's compressed window. */
static bool audio_read_input(void) {
  if (input_eof) {
    return true;
  }
  size_t read_size = 0U;
  bool read_ok = storage_music_read(
      input + input_size, sizeof(input) - input_size, &read_size, &input_eof);
  input_size += read_size;
  return read_ok;
}

typedef enum {
  AUDIO_DECODE_ERROR,
  AUDIO_DECODE_EOF,
  AUDIO_DECODE_FRAME_READY
} audio_decode_result_t;

/* Consumed metadata/invalid bytes are discarded;
 * minimp3 retains Layer III's bit reservoir between valid frames. */
static audio_decode_result_t audio_decode_frame(void) {
  for (;;) {
    if (!audio_read_input()) {
      return AUDIO_DECODE_ERROR;
    }
    if (input_size == 0U) {
      return AUDIO_DECODE_EOF;
    }
    mp3dec_frame_info_t info = {0};
    AUDIO_BENCHMARK_BEGIN(decode_start);
    const int frames =
        mp3dec_decode_frame(&decoder, input, (int)input_size, decoded, &info);
    AUDIO_BENCHMARK_END(AUDIO_BENCH_DECODE, decode_start, 0U);
    if (info.frame_bytes <= 0) {
      if (!input_eof) {
        printf("Audio: decoder could not advance through MP3 data\r\n");
      }
      return input_eof ? AUDIO_DECODE_EOF : AUDIO_DECODE_ERROR;
    }

    uint32_t header_duration_seconds = 0U;
    bool header_duration_known = false;
    if (sample_rate == 0U && frames != 0 &&
        (info.hz == 44100 || info.hz == 48000)) {
      header_duration_known = audio_duration_parse_vbr_header(
          input + info.frame_offset,
          (size_t)info.frame_bytes - (size_t)info.frame_offset,
          (uint8_t)info.channels, (uint32_t)frames, (uint32_t)info.hz,
          &header_duration_seconds);
    }

    size_t consumed = (size_t)info.frame_bytes;
    if (info.hz == 0 && !input_eof && consumed == input_size) {
      /* A tag or unsynchronized block can end partway through a frame. Keep
       * its tail so the next read can find a header crossing this boundary. */
      consumed -= AUDIO_SYNC_TAIL_BYTES;
    }
    input_size -= consumed;
    memmove(input, input + consumed, input_size);
    if (frames == 0) {
      continue;
    }

    /* minimp3 only produces Layer III PCM with one or two channels. */
#ifdef AUDIO_BENCHMARK_AUTORUN
    if (benchmark.test != NULL && info.channels != 2) {
      printf("Audio: expected stereo MP3 for benchmark; got %d channels\r\n",
             info.channels);
      return AUDIO_DECODE_ERROR;
    }
#endif
    if (sample_rate == 0U) {
      if (info.hz != 44100 && info.hz != 48000) {
        printf("Audio: expected 44.1/48 kHz MP3; got %d Hz\r\n", info.hz);
        return AUDIO_DECODE_ERROR;
      }
      if (header_duration_known) {
        atomic_store(&duration_seconds, header_duration_seconds);
      } else if (info.bitrate_kbps > 0) {
        const uint64_t bytes_per_second =
            (uint64_t)(uint32_t)info.bitrate_kbps * 125U;
        atomic_store(&duration_seconds,
                     audio_duration_from_bytes(track_bytes, bytes_per_second));
      }
      sample_rate = (uint32_t)info.hz;
    } else if (sample_rate != (uint32_t)info.hz) {
      printf("Audio: sample rate changed within the track\r\n");
      return AUDIO_DECODE_ERROR;
    }
    decoded_frames = (size_t)frames;
    decoded_source_frames += decoded_frames;
    decoded_channels = (uint8_t)info.channels;
    return AUDIO_DECODE_FRAME_READY;
  }
}

/* Drain the current PCM block before decoding another. At EOF, finish
 * interpolation using the last decoded frame, then pad the half with silence.
 */
static bool audio_fill_half(int16_t *samples, bool *last) {
  *last = false;
  /* Use one set of playback controls for this entire output half. */
  uint8_t playback_volume = audio_get_volume();
  audio_speed_t playback_speed = audio_get_speed();
  audio_filter_t playback_filter = audio_get_filter();
  audio_eq_t playback_equalizer = audio_get_eq();
#ifdef AUDIO_BENCHMARK_AUTORUN
  if (benchmark.test != NULL) {
    playback_volume = benchmark.test->volume;
    playback_speed = benchmark.test->speed;
    playback_filter = benchmark.test->filter;
    playback_equalizer = benchmark.test->eq;
  }
#endif
#ifdef AUDIO_BENCHMARK
  audio_benchmark_controls(playback_volume, playback_speed, playback_filter,
                           playback_equalizer);
#endif
  const size_t half_frames = AUDIO_OUTPUT_HALF_SAMPLES / 2U;
  size_t written = 0U;
  for (;;) {
    AUDIO_BENCHMARK_BEGIN(dsp_start);
    if (sample_rate != 0U) {
      audio_pcm_pipeline_configure(&postprocess, sample_rate, playback_filter,
                                   playback_equalizer);
    }
    const size_t produced = audio_pcm_pipeline_write(
        &postprocess, playback_speed, playback_volume, samples + written * 2U,
        half_frames - written, false);
    AUDIO_BENCHMARK_END(AUDIO_BENCH_DSP, dsp_start, produced);
    written += produced;
    if (written == half_frames) {
      return true;
    }
    audio_decode_result_t result = audio_decode_frame();
#if defined(AUDIO_BENCHMARK_AUTORUN) || defined(AUDIO_BENCHMARK_INTEGRATION)
    bool rewind_at_eof =
        result == AUDIO_DECODE_EOF && decoded_source_frames != 0U;
#ifdef AUDIO_BENCHMARK_AUTORUN
    rewind_at_eof = rewind_at_eof && benchmark.test != NULL;
#endif
    if (rewind_at_eof) {
      /* Keep the output cursor, DSP state and DMA running across the rewind. */
      if (!storage_music_rewind()) {
        return false;
      }
      mp3dec_init(&decoder);
      input_size = 0U;
      input_eof = false;
      decoded_source_frames = 0U;
      result = audio_decode_frame();
      if (result != AUDIO_DECODE_FRAME_READY) {
        return false;
      }
#ifdef AUDIO_BENCHMARK_AUTORUN
      ++benchmark.rewinds;
#endif
    }
#endif
    if (result == AUDIO_DECODE_ERROR) {
      return false;
    }
    if (result == AUDIO_DECODE_EOF) {
      AUDIO_BENCHMARK_BEGIN(tail_start);
      const size_t tail = audio_pcm_pipeline_write(
          &postprocess, playback_speed, playback_volume, samples + written * 2U,
          half_frames - written, true);
      AUDIO_BENCHMARK_END(AUDIO_BENCH_DSP, tail_start, tail);
      written += tail;
      memset(samples + written * 2U, 0,
             (AUDIO_OUTPUT_HALF_SAMPLES - written * 2U) * sizeof(*samples));
      *last = true;
      return true;
    }
    audio_pcm_pipeline_begin_frame(&postprocess, decoded, decoded_frames,
                                   decoded_channels);
  }
}

/* The pipeline cursor is relative to its current block of decoded PCM.
 * Snapshot the end position for each half before reusing the staging area. */
static uint32_t audio_prepared_seconds(bool last) {
  if (sample_rate == 0U) {
    return 0U;
  }
  if (last) {
    return audio_duration_from_frames(decoded_source_frames, sample_rate);
  }
  const uint64_t block_start = decoded_source_frames - postprocess.input_frames;
  const int64_t position_quarters =
      (int64_t)block_start * AUDIO_PCM_QUARTERS_PER_FRAME +
      postprocess.position_quarters;
  if ((uint64_t)position_quarters >
      decoded_source_frames * AUDIO_PCM_QUARTERS_PER_FRAME) {
    return decoded_source_frames / sample_rate;
  }
  return (uint64_t)position_quarters /
         ((uint64_t)sample_rate * AUDIO_PCM_QUARTERS_PER_FRAME);
}

static bool audio_finish(audio_state_t final_state) {
  bool stopped = audio_output_stop();
  if (!stopped) {
    printf("Audio: I2S stop failed; restart required\r\n");
    final_state = AUDIO_ERROR;
  }
  if (!storage_music_close()) {
    final_state = AUDIO_ERROR;
  }
  if (final_state == AUDIO_STOPPED) {
    atomic_store(&position_seconds, 0U);
    atomic_store(&duration_seconds, 0U);
  }
  atomic_store(&state, final_state);
#ifdef AUDIO_BENCHMARK
  audio_benchmark_finish(final_state);
#endif
  return stopped;
}

static bool audio_start_song(const char *filename) {
  /* Do not prime the output buffers until I2S has released them. */
  if (!audio_finish(AUDIO_STOPPED)) {
    return false;
  }
  atomic_store(&state, AUDIO_LOADING);
  if (!storage_music_open(filename)) {
    return false;
  }
  track_bytes = storage_music_size();
  decoded_source_frames = 0U;
  mp3dec_init(&decoder);
  audio_pcm_pipeline_reset(&postprocess);
  input_size = decoded_frames = 0U;
  sample_rate = 0U;
  input_eof = false;

  for (uint8_t half = 0U; half < 2U; ++half) {
    if (!audio_fill_half(output[half], &half_eof[half])) {
      printf("Audio: could not decode MP3 data\r\n");
      return false;
    }
    half_position_seconds[half] = audio_prepared_seconds(half_eof[half]);
  }
  if (decoded_frames == 0U) {
    printf("Audio: could not decode MP3 data\r\n");
    return false;
  }
#ifdef AUDIO_BENCHMARK_AUTORUN
  if (benchmark.test != NULL && sample_rate != benchmark.expected_rate) {
    printf("Audio: expected %lu Hz for benchmark; got %lu Hz\r\n",
           (unsigned long)benchmark.expected_rate, (unsigned long)sample_rate);
    return false;
  }
#endif
#ifdef AUDIO_BENCHMARK
  audio_benchmark_start(filename, sample_rate);
#endif
  if (!audio_output_start(output, sample_rate)) {
    printf("Audio: I2S DMA start failed\r\n");
    return false;
  }
  last_dma_tick = osKernelGetTickCount();

  atomic_store(&state, AUDIO_PLAYING);
  return true;
}

static void audio_process_command(void) {
  const audio_state_t current = audio_get_state();
  const bool active = current == AUDIO_PLAYING || current == AUDIO_PAUSED;
  audio_command_t command;
  /* Wait for a command while idle. During playback, audio_run waits for
   * DMA events between command checks. */
  if (osMessageQueueGet(commands, &command, NULL,
                        active ? 0U : osWaitForever) != osOK) {
    return;
  }
  if (command.type == AUDIO_COMMAND_PLAY ||
      (command.type == AUDIO_COMMAND_RESUME && !active)) {
    if (!audio_start_song(command.filename)) {
      audio_finish(AUDIO_ERROR);
    }
  } else if (command.type == AUDIO_COMMAND_STOP) {
    audio_finish(AUDIO_STOPPED);
  } else if (command.type == AUDIO_COMMAND_SPEAKER) {
    audio_output_set_speaker_enabled(command.speaker_enabled);
  } else if ((command.type == AUDIO_COMMAND_TOGGLE && active) ||
             (command.type == AUDIO_COMMAND_PAUSE &&
              current == AUDIO_PLAYING) ||
             (command.type == AUDIO_COMMAND_RESUME &&
              current == AUDIO_PAUSED)) {
    const bool paused = current == AUDIO_PLAYING;
    if (!audio_output_pause(paused)) {
      audio_finish(AUDIO_ERROR);
    } else {
      last_dma_tick = osKernelGetTickCount();
      atomic_store(&state, paused ? AUDIO_PAUSED : AUDIO_PLAYING);
    }
  }
}

/* Return a terminal state for the caller to stop DMA and close the stream. */
static audio_state_t audio_process_output(audio_state_t current) {
  uint8_t half;
  osStatus_t result =
      audio_output_wait(&half, APP_MS_TO_TICKS(AUDIO_EVENT_WAIT_MS));
  if (result == osErrorTimeout || result == osErrorResource) {
    if (current == AUDIO_PLAYING &&
        osKernelGetTickCount() - last_dma_tick >
            APP_MS_TO_TICKS(AUDIO_DMA_TIMEOUT_MS)) {
#ifdef AUDIO_BENCHMARK
      audio_benchmark_fault(AUDIO_BENCH_DMA_TIMEOUT);
#endif
      printf("Audio: DMA completion timeout\r\n");
      return AUDIO_ERROR;
    }
    return current;
  }
  last_dma_tick = osKernelGetTickCount();
  if (result != osOK) {
    printf("Audio: I2S DMA event error\r\n");
    return AUDIO_ERROR;
  }
  atomic_store(&position_seconds, half_position_seconds[half]);
  if (half_eof[half]) {
    atomic_store(&duration_seconds, half_position_seconds[half]);
    return AUDIO_FINISHED;
  }
  bool last;
  if (!audio_fill_half(staged, &last)) {
    printf("Audio: fill failed\r\n");
    return AUDIO_ERROR;
  }
  if (!audio_output_refill(half, staged)) {
    printf("Audio: refill missed\r\n");
    return AUDIO_ERROR;
  }
  half_eof[half] = last;
  half_position_seconds[half] = audio_prepared_seconds(last);
  return current;
}

#ifdef AUDIO_BENCHMARK_AUTORUN
audio_benchmark_result_t audio_run_benchmark_case(
    const char *filename, uint32_t expected_rate, uint32_t duration_ms,
    const audio_benchmark_case_t *test) {
  benchmark.test = test;
  benchmark.expected_rate = expected_rate;
  benchmark.rewinds = 0U;
  uint32_t elapsed_ms = 0U;
  audio_state_t final_state = AUDIO_ERROR;
  if (audio_start_song(filename)) {
    const uint32_t start_ms = HAL_GetTick();
    audio_state_t next = AUDIO_PLAYING;
    do {
      next = audio_process_output(AUDIO_PLAYING);
      elapsed_ms = HAL_GetTick() - start_ms;
    } while (next == AUDIO_PLAYING && elapsed_ms < duration_ms);
    final_state = next == AUDIO_PLAYING ? AUDIO_STOPPED : next;
  }
  audio_finish(final_state);
  benchmark.test = NULL;
  return (audio_benchmark_result_t){
      .elapsed_ms = elapsed_ms,
      .rewinds = benchmark.rewinds,
      .passed = audio_get_state() == AUDIO_STOPPED &&
                elapsed_ms >= duration_ms && audio_benchmark_case_passed(test),
  };
}
#endif

void audio_run(void) {
#if defined(AUDIO_BENCHMARK_AUTORUN) || defined(AUDIO_BENCHMARK_INTEGRATION)
  audio_output_set_speaker_enabled(false);
#endif
#ifdef AUDIO_BENCHMARK_AUTORUN
  audio_benchmark_run_suite();
  atomic_store(&benchmark_running, false);
#endif
  for (;;) {
    audio_process_command();
    const audio_state_t current = audio_get_state();
    if (current == AUDIO_PLAYING || current == AUDIO_PAUSED) {
      const audio_state_t next = audio_process_output(current);
      if (next != current) {
        audio_finish(next);
      }
    }
  }
}
