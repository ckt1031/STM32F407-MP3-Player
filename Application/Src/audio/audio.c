#include "audio/audio.h"
#include "audio/audio_output.h"

#include "fatfs.h"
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
#define AUDIO_SECTOR_BYTES 512U
#define AUDIO_SYNC_TAIL_BYTES                                                  \
  1536U /* One maximum standard MP3 frame + header. */
#define AUDIO_COMMAND_CAPACITY 4U
#define AUDIO_EVENT_WAIT_TICKS 10U /* Current CubeMX tick rate is 1 kHz. */

static AUDIO_CPU_RAM mp3dec_t decoder;
static AUDIO_CPU_RAM uint8_t input[AUDIO_INPUT_BYTES];
static AUDIO_CPU_RAM int16_t decoded[MINIMP3_MAX_SAMPLES_PER_FRAME];
/* SDIO and I2S DMA require main SRAM, never CCM. */
static _Alignas(4) uint8_t sd_sector[AUDIO_SECTOR_BYTES];
static int16_t output[2][AUDIO_OUTPUT_HALF_SAMPLES];
static int16_t staged[AUDIO_OUTPUT_HALF_SAMPLES];
static FIL song;
static size_t input_size;
static size_t decoded_position;
static size_t decoded_frames;
static uint8_t decoded_channels;
static bool input_eof;
static bool half_eof[2];
static bool file_open;
static bool output_available = true;
static uint32_t last_dma_tick;

static atomic_int state = AUDIO_STOPPED;
static atomic_uint volume = AUDIO_DEFAULT_VOLUME;
static osMessageQueueId_t commands;

typedef enum {
  AUDIO_COMMAND_PLAY,
  AUDIO_COMMAND_TOGGLE,
  AUDIO_COMMAND_STOP
} audio_command_type_t;
typedef struct {
  audio_command_type_t type;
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

uint8_t audio_get_volume(void) { return (uint8_t)atomic_load(&volume); }

void audio_set_volume(uint8_t value) {
  atomic_store(&volume, value <= 100U ? value : 100U);
}

bool audio_play(const char *filename) {
  size_t length = strlen(filename);
  if (length == 0U || length >= STORAGE_NAME_SIZE ||
      strchr(filename, '/') != NULL || strchr(filename, '\\') != NULL) {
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

bool audio_stop(void) {
  const audio_command_t command = {.type = AUDIO_COMMAND_STOP};
  return osMessageQueuePut(commands, &command, 0U, 0U) == osOK;
}

/* Read aligned sectors into SRAM, then copy compressed bytes to CCM. FatFs
 * owns card serialization; storage also serializes timeout/abort cleanup. */
static bool audio_read_input(void) {
  while (!input_eof && sizeof(input) - input_size >= sizeof(sd_sector)) {
    UINT read_size = 0U;
    if (storage_file_read(&song, sd_sector, sizeof(sd_sector), &read_size) !=
        FR_OK) {
      return false;
    }
    memcpy(input + input_size, sd_sector, read_size);
    input_size += read_size;
    input_eof = read_size < sizeof(sd_sector);
  }
  return true;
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
    int frames =
        mp3dec_decode_frame(&decoder, input, (int)input_size, decoded, &info);
    if (info.frame_bytes <= 0) {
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
      if (info.hz != 48000 || (info.channels != 1 && info.channels != 2) ||
          info.layer != 3) {
        printf("Audio: expected 48 kHz mono/stereo MP3; "
               "got %d Hz, %d channels, layer %d\r\n",
               info.hz, info.channels, info.layer);
        return -1;
      }
      decoded_position = 0U;
      decoded_frames = (size_t)frames;
      decoded_channels = (uint8_t)info.channels;
      return 1;
    }
  }
}

/* Preserve stereo left/right, or duplicate mono into both output channels.
 * minimp3 returns frames per channel, so advance once per output stereo frame,
 * regardless of the input channel count. Volume scales both signed samples. */
static bool audio_fill_half(int16_t *samples, bool *last) {
  *last = false;
  uint32_t gain = atomic_load(&volume);
  for (size_t i = 0U; i < AUDIO_OUTPUT_HALF_SAMPLES; i += 2U) {
    if (decoded_position == decoded_frames) {
      int result = audio_decode_frame();
      if (result < 0) {
        return false;
      }
      if (result == 0) {
        memset(samples + i, 0,
               (AUDIO_OUTPUT_HALF_SAMPLES - i) * sizeof(*samples));
        *last = true;
        return true;
      }
    }
    size_t left_index = decoded_position * decoded_channels;
    size_t right_index = left_index + (decoded_channels == 2U ? 1U : 0U);
    samples[i] = (int16_t)((int32_t)decoded[left_index] * (int32_t)gain / 100);
    samples[i + 1U] =
        (int16_t)((int32_t)decoded[right_index] * (int32_t)gain / 100);
    ++decoded_position;
  }
  return true;
}

static void audio_finish(audio_state_t final_state) {
  if (!audio_output_stop()) {
    /* DMA ownership is uncertain. Keep all buffers alive and never reuse them.
     */
    printf("Audio: I2S stop failed; restart required\r\n");
    output_available = false;
    final_state = AUDIO_ERROR;
  }
  if (file_open) {
    if (storage_file_close(&song) != FR_OK) {
      printf("Audio: could not close MP3 file\r\n");
      final_state = AUDIO_ERROR;
    }
    file_open = false;
  }
  atomic_store(&state, final_state);
}

static bool audio_start_song(const char *filename) {
  audio_finish(AUDIO_STOPPED);
  if (!output_available) {
    return false;
  }
  atomic_store(&state, AUDIO_LOADING);
  char path[sizeof SDPath + sizeof "music/" + STORAGE_NAME_SIZE];
  snprintf(path, sizeof(path), "%smusic/%s", SDPath, filename);
  FRESULT result = storage_file_open(&song, path);
  if (result != FR_OK) {
    printf("Audio: could not open MP3 file (%d)\r\n", (int)result);
    return false;
  }
  file_open = true;
  memset(&decoder, 0, sizeof(decoder));
  mp3dec_init(&decoder);
  input_size = decoded_position = decoded_frames = 0U;
  decoded_channels = 0U;
  input_eof = false;
  if (!audio_fill_half(output[0], &half_eof[0]) ||
      !audio_fill_half(output[1], &half_eof[1]) || decoded_frames == 0U) {
    printf("Audio: could not decode MP3 data\r\n");
    return false;
  }
  if (!audio_output_start(output)) {
    printf("Audio: I2S DMA start failed\r\n");
    return false;
  }
  last_dma_tick = osKernelGetTickCount();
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
      if (command.type == AUDIO_COMMAND_PLAY) {
        if (!audio_start_song(command.filename)) {
          audio_finish(AUDIO_ERROR);
        }
      } else if (command.type == AUDIO_COMMAND_STOP) {
        audio_finish(AUDIO_STOPPED);
      } else if (active) {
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
    osStatus_t result = audio_output_wait(&half, AUDIO_EVENT_WAIT_TICKS);
    if (result == osErrorTimeout || result == osErrorResource) {
      if (current == AUDIO_PLAYING &&
          osKernelGetTickCount() - last_dma_tick > osKernelGetTickFreq() / 5U) {
        printf("Audio: DMA completion timeout\r\n");
        audio_finish(AUDIO_ERROR);
      }
      continue;
    }
    last_dma_tick = osKernelGetTickCount();
    if (result != osOK || half == AUDIO_OUTPUT_ERROR) {
      printf("Audio: I2S DMA event error\r\n");
      audio_finish(AUDIO_ERROR);
    } else if (half_eof[half]) {
      audio_finish(AUDIO_FINISHED);
    } else {
      bool last;
      if (!audio_fill_half(staged, &last) ||
          !audio_output_refill(half, staged)) {
        printf("Audio: SD/decode failure or DMA refill deadline missed\r\n");
        audio_finish(AUDIO_ERROR);
      } else {
        half_eof[half] = last;
      }
    }
  }
}
