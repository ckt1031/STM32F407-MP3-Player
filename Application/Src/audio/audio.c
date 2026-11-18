#include "audio/audio.h"
#include "audio/audio_output.h"
#include "audio/audio_pcm_pipeline.h"

#include "app_util.h"
#include "cmsis_os2.h"
#include "minimp3.h"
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
static AUDIO_CPU_RAM int16_t decoded[MINIMP3_MAX_SAMPLES_PER_FRAME];
/* I2S DMA requires main SRAM, never CCM. */
static int16_t output[2][AUDIO_OUTPUT_HALF_SAMPLES];
static int16_t staged[AUDIO_OUTPUT_HALF_SAMPLES];
static audio_pcm_pipeline_t postprocess;
static size_t input_size;
static size_t decoded_frames;
static uint8_t decoded_channels;
static uint32_t sample_rate;
static uint64_t track_bytes;
static uint64_t decoded_source_frames;
static uint32_t half_position_seconds[2];
static bool input_eof;
static bool half_eof[2];
static bool output_available = true;
static uint32_t last_dma_tick;
static uint32_t sd_read_ticks;
static uint32_t decode_ticks;

static atomic_int state = AUDIO_STOPPED;
static atomic_uint position_seconds;
static atomic_uint duration_seconds;
static atomic_uint volume = AUDIO_DEFAULT_VOLUME;
static atomic_bool speaker_enabled = true;
static atomic_int speed = AUDIO_SPEED_1_0X;
static atomic_int filter = AUDIO_FILTER_BYPASS;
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

void audio_set_volume(uint8_t value) {
  atomic_store(&volume, value <= 100U ? value : 100U);
}

bool audio_set_speaker_enabled(bool enabled) {
  const audio_command_t command = {
      .type = AUDIO_COMMAND_SPEAKER,
      .speaker_enabled = enabled,
  };
  if (osMessageQueuePut(commands, &command, 0U, 0U) != osOK) {
    return false;
  }
  atomic_store(&speaker_enabled, enabled);
  return true;
}

bool audio_get_speaker_enabled(void) {
  return atomic_load(&speaker_enabled);
}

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
      .bass = (int8_t)((int32_t)(value & 0xFFU) -
                       (int32_t)AUDIO_EQ_STORAGE_BIAS),
      .mid = (int8_t)((int32_t)((value >> 8U) & 0xFFU) -
                      (int32_t)AUDIO_EQ_STORAGE_BIAS),
      .treble = (int8_t)((int32_t)((value >> 16U) & 0xFFU) -
                         (int32_t)AUDIO_EQ_STORAGE_BIAS),
  };
}

bool audio_set_eq(audio_eq_t value) {
  if (value.bass < AUDIO_EQ_GAIN_MIN_DB ||
      value.bass > AUDIO_EQ_GAIN_MAX_DB ||
      value.mid < AUDIO_EQ_GAIN_MIN_DB || value.mid > AUDIO_EQ_GAIN_MAX_DB ||
      value.treble < AUDIO_EQ_GAIN_MIN_DB ||
      value.treble > AUDIO_EQ_GAIN_MAX_DB) {
    return false;
  }
  uint32_t packed =
      (uint32_t)(value.bass + AUDIO_EQ_STORAGE_BIAS) |
      ((uint32_t)(value.mid + AUDIO_EQ_STORAGE_BIAS) << 8U) |
      ((uint32_t)(value.treble + AUDIO_EQ_STORAGE_BIAS) << 16U);
  atomic_store(&equalizer, packed);
  return true;
}

bool audio_play(const char *filename) {
  size_t length = strlen(filename);
  if (length == 0U || length >= STORAGE_NAME_SIZE ||
      strpbrk(filename, "/\\") != NULL) {
    return false;
  }
  audio_command_t command = {.type = AUDIO_COMMAND_PLAY};
  memcpy(command.filename, filename, length + 1U);
  return osMessageQueuePut(commands, &command, 0U, 0U) == osOK;
}

bool audio_toggle_pause(void) {
  const audio_command_t command = {.type = AUDIO_COMMAND_TOGGLE};
  return osMessageQueuePut(commands, &command, 0U, 0U) == osOK;
}

bool audio_set_playing(bool playing, const char *filename) {
  audio_command_t command = {
      .type = playing ? AUDIO_COMMAND_RESUME : AUDIO_COMMAND_PAUSE};
  if (playing) {
    size_t length = strlen(filename);
    if (length == 0U || length >= sizeof(command.filename)) {
      return false;
    }
    memcpy(command.filename, filename, length + 1U);
  }
  return osMessageQueuePut(commands, &command, 0U, 0U) == osOK;
}

bool audio_stop(void) {
  const audio_command_t command = {.type = AUDIO_COMMAND_STOP};
  return osMessageQueuePut(commands, &command, 0U, 0U) == osOK;
}

/* Storage supplies bytes; this module owns the decoder's compressed window. */
static bool audio_read_input(void) {
  if (input_eof) {
    return true;
  }
  size_t read_size = 0U;
  uint32_t started = osKernelGetTickCount();
  bool read_ok = storage_music_read(
      input + input_size, sizeof(input) - input_size, &read_size, &input_eof);
  sd_read_ticks += osKernelGetTickCount() - started;
  input_size += read_size;
  return read_ok;
}

/* One frame, EOF, or failure. Consumed metadata/invalid bytes are discarded;
 * minimp3 retains Layer III's bit reservoir between valid frames. */
static int audio_decode_frame(void) {
  for (;;) {
    if (!audio_read_input()) {
      return -1;
    }
    if (input_size == 0U) {
      return 0;
    }
    mp3dec_frame_info_t info = {0};
    uint32_t started = osKernelGetTickCount();
    int frames =
        mp3dec_decode_frame(&decoder, input, (int)input_size, decoded, &info);
    decode_ticks += osKernelGetTickCount() - started;
    if (info.frame_bytes <= 0) {
      if (!input_eof) {
        printf("Audio: decoder could not advance through MP3 data\r\n");
      }
      return input_eof ? 0 : -1;
    }
    size_t consumed = (size_t)info.frame_bytes;
    if (info.hz == 0 && !input_eof && consumed == input_size) {
      /* A tag or unsynchronized block can end partway through a frame. Keep
       * its tail so the next read can find a header crossing this boundary. */
      consumed -= AUDIO_SYNC_TAIL_BYTES;
    }
    input_size -= consumed;
    memmove(input, input + consumed, input_size);
    if (frames > 0) {
      if ((info.hz != 44100 && info.hz != 48000) ||
          (info.channels != 1 && info.channels != 2) || info.layer != 3) {
        printf("Audio: expected 44.1/48 kHz mono/stereo MP3; "
               "got %d Hz, %d channels, layer %d\r\n",
               info.hz, info.channels, info.layer);
        return -1;
      }
      if (sample_rate != 0U && sample_rate != (uint32_t)info.hz) {
        printf("Audio: sample rate changed within the track\r\n");
        return -1;
      }
      if (sample_rate == 0U && info.bitrate_kbps > 0) {
        uint32_t bytes_per_second = (uint32_t)info.bitrate_kbps * 125U;
        atomic_store(&duration_seconds,
                     (track_bytes + bytes_per_second - 1U) / bytes_per_second);
      }
      sample_rate = (uint32_t)info.hz;
      decoded_frames = (size_t)frames;
      decoded_source_frames += decoded_frames;
      decoded_channels = (uint8_t)info.channels;
      return 1;
    }
  }
}

static bool audio_fill_half(int16_t *samples, bool *last) {
  *last = false;
  sd_read_ticks = 0U;
  decode_ticks = 0U;
  const uint8_t gain = (uint8_t)atomic_load(&volume);
  const audio_speed_t playback_speed = audio_get_speed();
  const audio_filter_t playback_filter = audio_get_filter();
  const audio_eq_t playback_equalizer = audio_get_eq();
  size_t written = 0U;
  for (;;) {
    if (sample_rate != 0U) {
      audio_pcm_pipeline_configure(&postprocess, sample_rate, playback_filter,
                                  playback_equalizer);
    }
    written += audio_pcm_pipeline_write(
        &postprocess, playback_speed, gain, samples + written * 2U,
        AUDIO_OUTPUT_HALF_SAMPLES / 2U - written, false);
    if (written == AUDIO_OUTPUT_HALF_SAMPLES / 2U) {
      return true;
    }
    int result = audio_decode_frame();
    if (result < 0) {
      return false;
    }
    if (result == 0) {
      written += audio_pcm_pipeline_write(
          &postprocess, playback_speed, gain, samples + written * 2U,
          AUDIO_OUTPUT_HALF_SAMPLES / 2U - written, true);
      memset(samples + written * 2U, 0,
             (AUDIO_OUTPUT_HALF_SAMPLES - written * 2U) * sizeof(*samples));
      *last = true;
      return true;
    }
    audio_pcm_pipeline_begin_frame(&postprocess, decoded, decoded_frames,
                                  decoded_channels);
  }
}

/* The pipeline cursor is relative to its current decoded PCM frame.
 * Snapshot the end position for each half before reusing the staging area. */
static uint32_t audio_prepared_seconds(bool last) {
  if (sample_rate == 0U) {
    return 0U;
  }
  if (last) {
    return decoded_source_frames / sample_rate;
  }
  int64_t position_q4 =
      (int64_t)(decoded_source_frames - postprocess.frame_frames) * 4 +
      postprocess.position_q4;
  if ((uint64_t)position_q4 > decoded_source_frames * 4U) {
    return decoded_source_frames / sample_rate;
  }
  return (uint64_t)position_q4 /
         ((uint64_t)4U * (uint64_t)sample_rate);
}

static void audio_finish(audio_state_t final_state) {
  if (!audio_output_stop()) {
    /* DMA ownership is uncertain. Keep all buffers alive and never reuse them.
     */
    printf("Audio: I2S stop failed; restart required\r\n");
    output_available = false;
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
}

static bool audio_start_song(const char *filename) {
  audio_finish(AUDIO_STOPPED);
  if (!output_available) {
    return false;
  }
  atomic_store(&state, AUDIO_LOADING);
  if (!storage_music_open(filename)) {
    return false;
  }
  track_bytes = storage_music_size();
  decoded_source_frames = 0U;
  memset(&decoder, 0, sizeof(decoder));
  mp3dec_init(&decoder);
  audio_pcm_pipeline_reset(&postprocess);
  input_size = decoded_frames = 0U;
  decoded_channels = 0U;
  sample_rate = 0U;
  input_eof = false;

  printf("Audio: loading %s\r\n", filename);

  for (uint8_t half = 0U; half < 2U; ++half) {
    uint32_t started = osKernelGetTickCount();
    bool filled = audio_fill_half(output[half], &half_eof[half]);
    uint32_t elapsed = osKernelGetTickCount() - started;

    printf("Audio: initial half=%u fill=%lu SD=%lu decode=%lu ticks ok=%u eof=%u\r\n",
           (unsigned)half, (unsigned long)elapsed, (unsigned long)sd_read_ticks,
           (unsigned long)decode_ticks, (unsigned)filled,
           (unsigned)half_eof[half]);

    if (!filled) {
      printf("Audio: could not decode MP3 data\r\n");

      return false;
    }
    half_position_seconds[half] = audio_prepared_seconds(half_eof[half]);
  }
  if (decoded_frames == 0U) {
    printf("Audio: could not decode MP3 data\r\n");
    return false;
  }
  if (!audio_output_start(output, sample_rate)) {
    printf("Audio: I2S DMA start failed\r\n");
    return false;
  }
  last_dma_tick = osKernelGetTickCount();

  printf("Audio: playing rate=%lu Hz tick_rate=%lu Hz\r\n",
         (unsigned long)sample_rate, (unsigned long)osKernelGetTickFreq());

  atomic_store(&state, AUDIO_PLAYING);
  return true;
}

void audio_run(void) {
  for (;;) {
    audio_state_t current = audio_get_state();
    bool active = current == AUDIO_PLAYING || current == AUDIO_PAUSED;
    audio_command_t command;
    /* Idle playback blocks without polling. During playback the DMA wait
     * below bounds command latency; the queue owns copies of all filenames. */
    if (osMessageQueueGet(commands, &command, NULL,
                          active ? 0U : osWaitForever) == osOK) {
      if (command.type == AUDIO_COMMAND_PLAY ||
          (command.type == AUDIO_COMMAND_RESUME && !active)) {
        if (!audio_start_song(command.filename)) {
          audio_finish(AUDIO_ERROR);
        }
      } else if (command.type == AUDIO_COMMAND_STOP) {
        audio_finish(AUDIO_STOPPED);
      } else if (command.type == AUDIO_COMMAND_SPEAKER) {
        audio_output_set_speaker_enabled(command.speaker_enabled);
      } else if (active &&
                 (command.type == AUDIO_COMMAND_TOGGLE ||
                  (command.type == AUDIO_COMMAND_PAUSE &&
                   current == AUDIO_PLAYING) ||
                  (command.type == AUDIO_COMMAND_RESUME &&
                   current == AUDIO_PAUSED))) {
        bool paused = current == AUDIO_PLAYING;
        if (!audio_output_pause(paused)) {
          audio_finish(AUDIO_ERROR);
        } else {
          last_dma_tick = osKernelGetTickCount();
          atomic_store(&state, paused ? AUDIO_PAUSED : AUDIO_PLAYING);
        }
      }
    }
    current = audio_get_state();
    if (current != AUDIO_PLAYING && current != AUDIO_PAUSED) {
      continue;
    }
    uint8_t half;
    osStatus_t result =
        audio_output_wait(&half, APP_MS_TO_TICKS(AUDIO_EVENT_WAIT_MS));
    if (result == osErrorTimeout || result == osErrorResource) {
      if (current == AUDIO_PLAYING &&
          osKernelGetTickCount() - last_dma_tick >
              APP_MS_TO_TICKS(AUDIO_DMA_TIMEOUT_MS)) {
        printf("Audio: DMA completion timeout\r\n");
        audio_finish(AUDIO_ERROR);
      }
      continue;
    }
    last_dma_tick = osKernelGetTickCount();
    if (result != osOK || half == AUDIO_OUTPUT_ERROR) {
      printf("Audio: I2S DMA event error\r\n");
      audio_finish(AUDIO_ERROR);
      continue;
    }
    atomic_store(&position_seconds, half_position_seconds[half]);
    if (half_eof[half]) {
      atomic_store(&duration_seconds, half_position_seconds[half]);
      audio_finish(AUDIO_FINISHED);
    } else {
      bool last;
      audio_output_refill_status_t refill_status = {0};
      uint32_t started = osKernelGetTickCount();
      if (!audio_fill_half(staged, &last)) {
        printf("Audio: fill failed half=%u fill=%lu SD=%lu decode=%lu ticks\r\n",
               (unsigned)half, (unsigned long)(osKernelGetTickCount() - started),
               (unsigned long)sd_read_ticks, (unsigned long)decode_ticks);

        audio_finish(AUDIO_ERROR);
      } else {
        if (!audio_output_refill(half, staged, &refill_status)) {
          uint32_t refill_ticks = osKernelGetTickCount() - started;
          audio_finish(AUDIO_ERROR);
          /* The CMSIS stack high-water mark is in bytes, not stack words. */
          printf("Audio: refill missed: total=%lu SD=%lu decode=%lu ticks; "
                 "DMA=%lu q=%lu; stack Audio=%lu B\r\n",
                 (unsigned long)refill_ticks, (unsigned long)sd_read_ticks,
                 (unsigned long)decode_ticks,
                 (unsigned long)refill_status.remaining_samples,
                 (unsigned long)refill_status.queued_halves,
                 (unsigned long)osThreadGetStackSpace(osThreadGetId()));
        } else {
          half_eof[half] = last;
          half_position_seconds[half] = audio_prepared_seconds(last);
        }
      }
    }
  }
}
