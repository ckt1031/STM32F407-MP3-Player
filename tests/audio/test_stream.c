/* Exercise the real streaming/decoder code with files instead of SDIO.
 * Static helpers stay private in firmware; including the source lets this
 * test inspect exact PCM continuity and EOF padding without a new public API.
 */
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#define AUDIO_CPU_RAM
#include "../../Application/Src/audio/audio.c"
#include "../../Application/Src/storage.c"

char SDPath[4] = "";
BYTE retSD;
FATFS SDFatFS;
SD_HandleTypeDef hsd;
osThreadId_t StorageHandle = (osThreadId_t)3;
static bool filesystem_locked;
static unsigned int abort_calls;
osThreadId_t UserInterfaceHandle = (osThreadId_t)1;
static bool read_failed;
static bool stop_ok = true;
static unsigned int start_calls;
static unsigned int read_calls;
static uint32_t output_sample_rate;
static size_t library_tracks;

FRESULT f_open(FIL *file, const char *path, BYTE mode) {
  assert(filesystem_locked && mode == FA_READ);
  file->handle = fopen(path, "rb");
  if (file->handle == NULL) {
    return FR_NOT_READY;
  }
  assert(fseek(file->handle, 0, SEEK_END) == 0);
  long size = ftell(file->handle);
  assert(size >= 0);
  file->size = (uint32_t)size;
  rewind(file->handle);
  return FR_OK;
}
FRESULT f_read(FIL *file, void *buffer, UINT size, UINT *read_size) {
  assert(filesystem_locked);
  assert((uintptr_t)buffer % 4U == 0U);
  assert(buffer == music_read_buffer);
  assert(size >= STORAGE_SECTOR_BYTES && size <= STORAGE_READ_BYTES);
  assert(size % STORAGE_SECTOR_BYTES == 0U);
  ++read_calls;
  if (read_failed)
    return FR_DISK_ERR;
  *read_size = (UINT)fread(buffer, 1U, size, file->handle);
  return FR_OK;
}
FRESULT f_close(FIL *file) {
  assert(filesystem_locked);
  return fclose(file->handle) == 0 ? FR_OK : FR_DISK_ERR;
}
/* The real storage module runs above these FatFs/RTOS boundaries. */
FRESULT f_mount(FATFS *fs, const char *path, BYTE option) {
  (void)fs;
  (void)path;
  (void)option;
  return FR_OK;
}
FRESULT f_opendir(DIR *directory, const char *path) {
  assert(filesystem_locked && strcmp(path, "music") == 0);
  directory->next = 0U;
  return FR_OK;
}
FRESULT f_readdir(DIR *directory, FILINFO *entry) {
  assert(filesystem_locked);
  size_t index = directory->next++;
  entry->fattrib = 0U;
  if (index == 0U) {
    strcpy(entry->fname, "folder.mp3");
    entry->fattrib = AM_DIR;
  } else if (index == 1U) {
    strcpy(entry->fname, "._hidden.mp3");
  } else if (index == 2U) {
    strcpy(entry->fname, "notes.txt");
  } else if (index - 3U < library_tracks) {
    snprintf(entry->fname, sizeof(entry->fname), "%zu.mp3", index - 3U);
  } else {
    entry->fname[0] = '\0';
  }
  return FR_OK;
}
FRESULT f_closedir(DIR *directory) {
  (void)directory;
  return FR_OK;
}
int HAL_SD_Abort(SD_HandleTypeDef *sd) {
  assert(sd == &hsd && filesystem_locked);
  ++abort_calls;
  return 0;
}
osMutexId_t osMutexNew(const osMutexAttr_t *attributes) {
  assert(attributes->attr_bits == osMutexPrioInherit);
  return (osMutexId_t)1;
}
osStatus_t osMutexAcquire(osMutexId_t mutex, uint32_t timeout) {
  (void)mutex;
  assert(timeout == osWaitForever && !filesystem_locked);
  filesystem_locked = true;
  return osOK;
}
osStatus_t osMutexRelease(osMutexId_t mutex) {
  (void)mutex;
  assert(filesystem_locked);
  filesystem_locked = false;
  return osOK;
}
uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags) {
  (void)thread;
  return flags;
}
uint32_t osThreadFlagsWait(uint32_t flags, uint32_t options, uint32_t timeout) {
  (void)flags;
  (void)options;
  (void)timeout;
  return osFlagsError;
}
bool audio_output_init(void) { return true; }
bool audio_output_stop(void) { return stop_ok; }
bool audio_output_start(int16_t samples[2][AUDIO_OUTPUT_HALF_SAMPLES],
                        uint32_t rate) {
  (void)samples;
  assert(rate == 44100U || rate == 48000U);
  output_sample_rate = rate;
  ++start_calls;
  return true;
}
bool audio_output_pause(bool paused) {
  (void)paused;
  return true;
}
void audio_output_set_speaker_enabled(bool enabled) { (void)enabled; }
bool audio_output_refill(uint8_t half, const int16_t *samples) {
  (void)half;
  (void)samples;
  return true;
}
osStatus_t audio_output_wait(uint8_t *half, uint32_t timeout) {
  (void)half;
  (void)timeout;
  return osErrorTimeout;
}

/* The command queue deliberately has the same bounded-copy behavior as CMSIS.
 */
static unsigned char queue[4][sizeof(audio_command_t)];
static uint32_t queue_count;
osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const void *attr) {
  (void)attr;
  assert(count == 4U && size == sizeof(audio_command_t));
  return queue;
}
osStatus_t osMessageQueuePut(osMessageQueueId_t q, const void *item, uint8_t p,
                             uint32_t t) {
  (void)q;
  (void)p;
  assert(t == 0U);
  if (queue_count == 4U)
    return osErrorResource;
  memcpy(queue[queue_count++], item, sizeof(audio_command_t));
  return osOK;
}
osStatus_t osMessageQueueGet(osMessageQueueId_t q, void *item, uint8_t *p,
                             uint32_t t) {
  (void)q;
  (void)p;
  (void)t;
  if (queue_count == 0U)
    return osErrorResource;
  memcpy(item, queue[0], sizeof(audio_command_t));
  --queue_count;
  memmove(queue, queue + 1, queue_count * sizeof(audio_command_t));
  return osOK;
}
uint32_t osKernelGetTickCount(void) { return 0U; }
uint32_t osKernelGetTickFreq(void) { return 1000U; }
osThreadId_t osThreadGetId(void) { return (osThreadId_t)2; }
uint32_t osThreadGetStackSpace(osThreadId_t thread) {
  (void)thread;
  return 8192U;
}

static float reference[200000];
static size_t reference_samples;
static size_t reference_channels;

static void decode_reference(const char *path) {
  FILE *file = fopen(path, "rb");
  assert(file != NULL);
  assert(fseek(file, 0, SEEK_END) == 0);
  long length = ftell(file);
  assert(length > 0 && fseek(file, 0, SEEK_SET) == 0);
  uint8_t *bytes = malloc((size_t)length);
  assert(bytes != NULL &&
         fread(bytes, 1, (size_t)length, file) == (size_t)length);
  fclose(file);
  mp3dec_t reference_decoder;
  memset(&reference_decoder, 0, sizeof(reference_decoder));
  mp3dec_init(&reference_decoder);
  size_t offset = 0U;
  reference_samples = 0U;
  reference_channels = 0U;
  while (offset < (size_t)length) {
    mp3dec_frame_info_t info = {0};
    mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int count = mp3dec_decode_frame(&reference_decoder, bytes + offset,
                                    (int)((size_t)length - offset), pcm, &info);
    if (info.frame_bytes == 0)
      break;
    offset += (size_t)info.frame_bytes;
    if (count > 0) {
      assert(info.channels == 1 || info.channels == 2);
      if (reference_channels != 0U) {
        assert(reference_channels == (size_t)info.channels);
      }
      reference_channels = (size_t)info.channels;
      size_t samples = (size_t)count * reference_channels;
      assert(reference_samples + samples < 200000U);
      memcpy(reference + reference_samples, pcm, samples * sizeof(*pcm));
      reference_samples += samples;
    }
  }
  assert(reference_samples > 0U);
  free(bytes);
}

static int32_t speed_step(audio_speed_t speed) {
  switch (speed) {
  case AUDIO_SPEED_0_5X:
    return 2;
  case AUDIO_SPEED_0_75X:
    return 3;
  case AUDIO_SPEED_1_25X:
    return 5;
  case AUDIO_SPEED_1_5X:
    return 6;
  case AUDIO_SPEED_2_0X:
    return 8;
  default:
    return 4;
  }
}

static int16_t interpolate(float first, float second, int32_t fraction,
                           uint8_t gain) {
  const double blend = fraction / 4.0;
  const double sample = first * (1.0 - blend) + second * blend;
  const long scaled = lround(sample * 32768.0 * gain / 100.0);
  if (scaled > INT16_MAX) {
    return INT16_MAX;
  }
  if (scaled < INT16_MIN) {
    return INT16_MIN;
  }
  return (int16_t)scaled;
}

static void check_stream_at(const char *path, uint8_t gain,
                            audio_speed_t speed) {
  decode_reference(path);
  assert(storage_music_open(strrchr(path, '/') + 1));
  memset(&decoder, 0, sizeof(decoder));
  mp3dec_init(&decoder);
  audio_pcm_pipeline_reset(&postprocess);
  input_size = decoded_frames = 0U;
  decoded_channels = 0U;
  sample_rate = 0U;
  input_eof = false;
  audio_set_volume(gain);
  audio_set_speed(speed);
  size_t reference_frames = reference_samples / reference_channels;
  size_t position_q4 = 0U;
  int32_t step = speed_step(speed);
  bool distinct_channels = false;
  bool last = false;
  while (!last) {
    assert(audio_fill_half(staged, &last));
    for (size_t i = 0; i < AUDIO_OUTPUT_HALF_SAMPLES; i += 2U) {
      int16_t left = 0, right = 0;
      if (position_q4 < reference_frames * 4U) {
        size_t index = position_q4 / 4U;
        int32_t fraction = (int32_t)(position_q4 % 4U);
        size_t sample = index * reference_channels;
        float left_first = reference[sample];
        float right_first = reference[sample + reference_channels - 1U];
        float left_second = left_first;
        float right_second = right_first;
        if (index + 1U < reference_frames) {
          left_second = reference[sample + reference_channels];
          right_second =
              reference[sample + 2U * reference_channels - 1U];
        }
        distinct_channels |= left_first != right_first;
        left = interpolate(left_first, left_second, fraction, gain);
        right = interpolate(right_first, right_second, fraction, gain);
        position_q4 += (size_t)step;
      }
      /* Single-precision interpolation can round a tie one count apart. */
      assert(abs(staged[i] - left) <= 1);
      assert(abs(staged[i + 1U] - right) <= 1);
    }
  }
  assert(position_q4 >= reference_frames * 4U);
  if (reference_channels == 2U) {
    /* Fixture must detect duplication or swapping. */
    assert(distinct_channels);
  }
  assert(storage_music_close());
  audio_set_speed(AUDIO_SPEED_1_0X);
}

static void check_stream(const char *path, uint8_t gain) {
  check_stream_at(path, gain, AUDIO_SPEED_1_0X);
}

static void check_prepared_position(void) {
  sample_rate = 48000U;
  decoded_source_frames = 48600U;
  postprocess.input_frames = 1152U;
  postprocess.position_quarters = 552 * AUDIO_PCM_QUARTERS_PER_FRAME - 1;
  assert(audio_prepared_seconds(false) == 0U);
  ++postprocess.position_quarters;
  assert(audio_prepared_seconds(false) == 1U);
  assert(audio_prepared_seconds(true) == 1U);
  sample_rate = 0U;
  decoded_source_frames = 0U;
  audio_pcm_pipeline_reset(&postprocess);
}

static void check_vbr_duration(void) {
  uint8_t frame[64] = {0};
  frame[1] = 0xFBU;
  const size_t xing_offset = 36U;
  memcpy(frame + xing_offset, "Xing", 4U);
  frame[xing_offset + 7U] = 1U;
  frame[xing_offset + 8U] = 0x00U;
  frame[xing_offset + 9U] = 0x00U;
  frame[xing_offset + 10U] = 0x03U;
  frame[xing_offset + 11U] = 0xE8U;
  uint32_t duration_seconds = 0U;
  assert(audio_duration_parse_vbr_header(frame, sizeof(frame), 2U, 1152U,
                                         48000U, &duration_seconds));
  assert(duration_seconds == 24U);

  memset(frame, 0, sizeof(frame));
  frame[1] = 0xFBU;
  memcpy(frame + 36U, "VBRI", 4U);
  frame[50U] = 0x00U;
  frame[51U] = 0x00U;
  frame[52U] = 0x01U;
  frame[53U] = 0x90U;
  assert(audio_duration_parse_vbr_header(frame, sizeof(frame), 2U, 1152U,
                                         48000U, &duration_seconds));
  assert(duration_seconds == 10U);

  memset(frame, 0, sizeof(frame));
  assert(!audio_duration_parse_vbr_header(frame, sizeof(frame), 2U, 1152U,
                                          48000U, &duration_seconds));
}

int main(void) {
  check_prepared_position();
  check_vbr_duration();
  assert(storage_init());
  assert(osMutexAcquire(filesystem_mutex, osWaitForever) == osOK);
  for (library_tracks = 8U; library_tracks <= 9U; ++library_tracks) {
    for (uint32_t page = 0U; page < 3U; ++page) {
      assert(storage_request(page));
      storage_scan_page();
      const storage_result_t *result = storage_result();
      size_t offset = page * STORAGE_PAGE_SIZE;
      size_t count = library_tracks - offset;
      assert(!result->error && result->page == page);
      assert(result->has_next == (count > STORAGE_PAGE_SIZE));
      assert(result->count == (result->has_next ? STORAGE_PAGE_SIZE : count));
      for (size_t i = 0U; i < result->count; ++i) {
        char name[16];
        snprintf(name, sizeof(name), "%zu.mp3", offset + i);
        assert(strcmp(result->names[i], name) == 0);
      }
    }
  }
  assert(osMutexRelease(filesystem_mutex) == osOK);
  assert(audio_init());
  assert(audio_get_speed() == AUDIO_SPEED_1_0X);
  audio_set_speed(AUDIO_SPEED_0_5X);
  assert(audio_get_speed() == AUDIO_SPEED_0_5X);
  audio_set_speed(AUDIO_SPEED_0_75X);
  assert(audio_get_speed() == AUDIO_SPEED_0_75X);
  audio_set_speed(AUDIO_SPEED_1_25X);
  assert(audio_get_speed() == AUDIO_SPEED_1_25X);
  audio_set_speed(AUDIO_SPEED_1_5X);
  assert(audio_get_speed() == AUDIO_SPEED_1_5X);
  audio_set_speed(AUDIO_SPEED_2_0X);
  assert(audio_get_speed() == AUDIO_SPEED_2_0X);
  audio_set_speed(AUDIO_SPEED_COUNT);
  assert(audio_get_speed() == AUDIO_SPEED_2_0X);
  audio_set_speed(AUDIO_SPEED_1_0X);
  assert(audio_get_filter() == AUDIO_FILTER_BYPASS);
  audio_eq_t equalizer = audio_get_eq();
  assert(equalizer.bass == 0 && equalizer.mid == 0 && equalizer.treble == 0);
  audio_set_filter(AUDIO_FILTER_LOW_PASS);
  assert(audio_get_filter() == AUDIO_FILTER_LOW_PASS);
  audio_set_filter((audio_filter_t)AUDIO_FILTER_COUNT);
  assert(audio_get_filter() == AUDIO_FILTER_LOW_PASS);
  audio_set_filter(AUDIO_FILTER_BYPASS);
  assert(audio_set_eq((audio_eq_t){.bass = -12, .mid = 7, .treble = 12}));
  equalizer = audio_get_eq();
  assert(equalizer.bass == -12 && equalizer.mid == 7 &&
         equalizer.treble == 12);
  assert(!audio_set_eq((audio_eq_t){.bass = 13}));
  assert(audio_set_eq((audio_eq_t){0}));
  /* Initial read-ahead uses two four-sector requests, rather than eight
   * separate one-sector transfers. Input comparison below checks continuity. */
  assert(storage_music_open("stereo.mp3"));
  input_size = 0U;
  input_eof = false;
  assert(audio_read_input());
  assert(input_size == AUDIO_INPUT_BYTES && read_calls == 2U);
  assert(storage_music_close());

  /* Decoder buffers may be unaligned or in CPU-only RAM. Only storage's
   * aligned SRAM buffer reaches the SD driver. Sub-sector space is unused. */
  _Alignas(4) uint8_t bytes[STORAGE_READ_BYTES + 1U];
  uint8_t expected[STORAGE_READ_BYTES];
  size_t received;
  bool eof;
  assert(storage_music_open("stereo.mp3"));
  unsigned int before_read = read_calls;
  assert(storage_music_read(bytes + 1U, STORAGE_SECTOR_BYTES - 1U, &received,
                            &eof));
  assert(received == 0U && !eof && read_calls == before_read);
  assert(storage_music_read(bytes + 1U, STORAGE_READ_BYTES, &received, &eof));
  assert(received == STORAGE_READ_BYTES && !eof);
  FILE *fixture = fopen("music/stereo.mp3", "rb");
  assert(fixture != NULL);
  assert(fread(expected, 1U, sizeof(expected), fixture) == sizeof(expected));
  assert(memcmp(bytes + 1U, expected, sizeof(expected)) == 0);
  fclose(fixture);
  assert(storage_music_close());
  char name[] = "mono.mp3";
  assert(audio_play(name));
  name[0] = 'X';
  audio_command_t command;
  assert(osMessageQueueGet(commands, &command, NULL, 0) == osOK);
  assert(strcmp(command.filename, "mono.mp3") == 0);
  assert(!audio_play("../escape.mp3"));
  for (size_t i = 0; i < 4U; ++i)
    assert(audio_stop());
  assert(!audio_stop());
  queue_count = 0U;
  assert(audio_get_speaker_enabled());
  assert(audio_set_speaker_enabled(false));
  assert(!audio_get_speaker_enabled());
  assert(osMessageQueueGet(commands, &command, NULL, 0) == osOK);
  assert(command.type == AUDIO_COMMAND_SPEAKER && !command.speaker_enabled);
  assert(audio_set_speaker_enabled(true));
  assert(audio_get_speaker_enabled());
  assert(osMessageQueueGet(commands, &command, NULL, 0) == osOK);
  assert(command.type == AUDIO_COMMAND_SPEAKER && command.speaker_enabled);

  check_stream("music/mono.mp3", 100U);
  check_stream("music/mono.mp3", 37U);
  check_stream("music/mono.mp3", 0U);
  check_stream("music/tagged.mp3", 100U);
  check_stream("music/short.mp3", 100U);
  check_stream("music/stereo.mp3", 100U);
  check_stream("music/stereo.mp3", 37U);
  check_stream("music/stereo.mp3", 0U);
  check_stream("music/stereo-tagged.mp3", 100U);
  check_stream("music/stereo-short.mp3", 100U);
  check_stream("music/mono.mp3", 100U);

  check_stream("music/44100.mp3", 100U);
  check_stream("music/44100.mp3", 37U);
  check_stream("music/44100.mp3", 0U);
  check_stream("music/44100-stereo.mp3", 100U);
  check_stream("music/44100-stereo.mp3", 37U);
  check_stream("music/44100-stereo.mp3", 0U);
  check_stream("music/44100-short.mp3", 100U);
  check_stream_at("music/mono.mp3", 100U, AUDIO_SPEED_0_75X);
  check_stream_at("music/mono.mp3", 37U, AUDIO_SPEED_1_25X);
  check_stream_at("music/mono.mp3", 100U, AUDIO_SPEED_0_5X);
  check_stream_at("music/mono.mp3", 37U, AUDIO_SPEED_1_5X);
  check_stream_at("music/mono.mp3", 100U, AUDIO_SPEED_2_0X);
  check_stream_at("music/stereo.mp3", 100U, AUDIO_SPEED_0_75X);
  check_stream_at("music/stereo.mp3", 37U, AUDIO_SPEED_1_25X);
  check_stream_at("music/stereo.mp3", 100U, AUDIO_SPEED_0_5X);
  check_stream_at("music/stereo.mp3", 37U, AUDIO_SPEED_1_5X);
  check_stream_at("music/stereo.mp3", 100U, AUDIO_SPEED_2_0X);
  check_stream_at("music/44100-stereo.mp3", 100U, AUDIO_SPEED_0_75X);
  check_stream_at("music/44100-stereo.mp3", 37U, AUDIO_SPEED_1_25X);
  check_stream_at("music/44100-stereo.mp3", 100U, AUDIO_SPEED_0_5X);
  check_stream_at("music/44100-stereo.mp3", 37U, AUDIO_SPEED_1_5X);
  check_stream_at("music/44100-stereo.mp3", 100U, AUDIO_SPEED_2_0X);

  assert(audio_start_song("stereo.mp3"));
  assert(audio_get_state() == AUDIO_PLAYING && decoded_channels == 2U);
  assert(output_sample_rate == 48000U);
  assert(audio_get_position_seconds() == 0U);
  assert(audio_get_duration_seconds() == 1U);
  assert(audio_start_song("vbr.mp3"));
  assert(audio_get_state() == AUDIO_PLAYING && decoded_channels == 2U);
  assert(output_sample_rate == 48000U);
  assert(audio_get_duration_seconds() == 12U);
  assert(audio_start_song("44100-stereo.mp3"));
  assert(audio_get_state() == AUDIO_PLAYING && decoded_channels == 2U);
  assert(output_sample_rate == 44100U);
  assert(audio_start_song("44100.mp3"));
  assert(audio_get_state() == AUDIO_PLAYING && decoded_channels == 1U);
  assert(output_sample_rate == 44100U);
  assert(audio_start_song("mono.mp3"));
  assert(audio_get_state() == AUDIO_PLAYING && decoded_channels == 1U);
  assert(output_sample_rate == 48000U);
  audio_finish(AUDIO_STOPPED);
  assert(!audio_start_song("32000.mp3"));
  audio_finish(AUDIO_ERROR);
  /* A new track may change rate; an active stream must retain its clock. */
  assert(audio_start_song("mixed-rate.mp3"));
  bool filled = true;
  bool last = false;
  while (filled && !last) {
    filled = audio_fill_half(staged, &last);
  }
  assert(!filled && output_sample_rate == 48000U);
  audio_finish(AUDIO_ERROR);
  assert(!audio_start_song("invalid.mp3"));
  audio_finish(AUDIO_ERROR);
  read_failed = true;
  assert(!audio_start_song("mono.mp3"));
  audio_finish(AUDIO_ERROR);
  read_failed = false;
  assert(abort_calls == 1U);
  unsigned int reads_after_failure = read_calls;
  assert(!storage_music_open("mono.mp3"));
  assert(read_calls == reads_after_failure);
  /* Simulate a fresh boot after the latched SD error. */
  filesystem_unavailable = false;
  assert(audio_start_song("mono.mp3"));
  assert(audio_get_state() == AUDIO_PLAYING);
  audio_finish(AUDIO_FINISHED);
  assert(audio_get_state() == AUDIO_FINISHED && !music_file_open);

  /* A failed stop must prevent decoding into a buffer DMA may still own. */
  stop_ok = false;
  unsigned int starts_before = start_calls;
  unsigned int reads_before = read_calls;
  assert(!audio_start_song("mono.mp3"));
  assert(start_calls == starts_before && read_calls == reads_before);
  puts("Audio stream: continuity, speeds, metadata, volume, EOF, format and "
       "ownership checks passed");
}
