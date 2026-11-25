/* Exercise the real streaming/decoder code with files instead of SDIO.
 * Static helpers stay private in firmware; including the source lets this
 * test inspect exact PCM continuity and EOF padding without a new public API.
 */
#include "unity.h"
#include <math.h>
#include <stdlib.h>
#define AUDIO_CPU_RAM
#include "../../Application/Src/audio/audio.c"
#include "../../Application/Src/storage.c"

char SDPath[4] = "0:/";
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
static unsigned int seek_calls;
static uint64_t last_seek_offset;
static uint32_t output_sample_rate;
static size_t library_tracks;
static FRESULT directory_result;
static unsigned int directory_opens;

FRESULT f_open(FIL *file, const char *path, BYTE mode) {
  TEST_ASSERT_TRUE(filesystem_locked && mode == FA_READ);
  TEST_ASSERT_EQUAL_STRING_LEN(SDPath, path, 3U);
  file->handle = fopen(path + 3U, "rb");
  if (file->handle == NULL) {
    return FR_NOT_READY;
  }
  TEST_ASSERT_TRUE(fseek(file->handle, 0, SEEK_END) == 0);
  long size = ftell(file->handle);
  TEST_ASSERT_TRUE(size >= 0);
  file->size = (uint32_t)size;
  rewind(file->handle);
  file->cltbl = NULL;
  return FR_OK;
}
FRESULT f_read(FIL *file, void *buffer, UINT size, UINT *read_size) {
  TEST_ASSERT_TRUE(filesystem_locked);
  TEST_ASSERT_TRUE((uintptr_t)buffer % 4U == 0U);
  TEST_ASSERT_TRUE(buffer == music_read_buffer);
  TEST_ASSERT_TRUE(size >= STORAGE_SECTOR_BYTES && size <= STORAGE_READ_BYTES);
  TEST_ASSERT_TRUE(size % STORAGE_SECTOR_BYTES == 0U);
  ++read_calls;
  if (read_failed)
    return FR_DISK_ERR;
  *read_size = (UINT)fread(buffer, 1U, size, file->handle);
  return FR_OK;
}
FRESULT f_lseek(FIL *file, FSIZE_t offset) {
  TEST_ASSERT_TRUE(filesystem_locked);
  if (offset == CREATE_LINKMAP) {
    TEST_ASSERT_NOT_NULL(file->cltbl);
    return FR_OK;
  }
  TEST_ASSERT_TRUE(offset <= file->size);
  ++seek_calls;
  last_seek_offset = offset;
  return fseek(file->handle, (long)offset, SEEK_SET) == 0 ? FR_OK
                                                          : FR_DISK_ERR;
}
FRESULT f_close(FIL *file) {
  TEST_ASSERT_TRUE(filesystem_locked);
  return fclose(file->handle) == 0 ? FR_OK : FR_DISK_ERR;
}
/* The real storage module runs above these FatFs/RTOS boundaries. */
FRESULT f_mount(FATFS *fs, const char *path, BYTE option) {
  TEST_ASSERT_EQUAL_PTR(&SDFatFS, fs);
  TEST_ASSERT_EQUAL_STRING("0:/", path);
  TEST_ASSERT_EQUAL_UINT8(0U, option);
  return FR_OK;
}
FRESULT f_opendir(DIR *directory, const char *path) {
  TEST_ASSERT_TRUE(filesystem_locked);
  TEST_ASSERT_EQUAL_STRING("0:/music", path);
  ++directory_opens;
  directory->next = 0U;
  return directory_result;
}
FRESULT f_readdir(DIR *directory, FILINFO *entry) {
  TEST_ASSERT_TRUE(filesystem_locked);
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
  TEST_ASSERT_TRUE(sd == &hsd && filesystem_locked);
  ++abort_calls;
  return 0;
}
osMutexId_t osMutexNew(const osMutexAttr_t *attributes) {
  TEST_ASSERT_TRUE(attributes->attr_bits == osMutexPrioInherit);
  return (osMutexId_t)1;
}
osStatus_t osMutexAcquire(osMutexId_t mutex, uint32_t timeout) {
  (void)mutex;
  TEST_ASSERT_TRUE(timeout == osWaitForever && !filesystem_locked);
  filesystem_locked = true;
  return osOK;
}
osStatus_t osMutexRelease(osMutexId_t mutex) {
  (void)mutex;
  TEST_ASSERT_TRUE(filesystem_locked);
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
  TEST_ASSERT_TRUE(rate == 44100U || rate == 48000U);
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

bool audio_spectrum_init(void) { return true; }
void audio_spectrum_update(const int16_t *pcm, size_t frames,
                           uint32_t sample_rate) {
  (void)pcm;
  (void)frames;
  (void)sample_rate;
}

/* The command queue deliberately has the same bounded-copy behavior as CMSIS.
 */
static unsigned char queue[4][sizeof(audio_command_t)];
static uint32_t queue_count;
osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const void *attr) {
  (void)attr;
  TEST_ASSERT_TRUE(count == 4U && size == sizeof(audio_command_t));
  return queue;
}
osStatus_t osMessageQueuePut(osMessageQueueId_t q, const void *item, uint8_t p,
                             uint32_t t) {
  (void)q;
  (void)p;
  TEST_ASSERT_TRUE(t == 0U);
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
  TEST_ASSERT_TRUE(file != NULL);
  TEST_ASSERT_TRUE(fseek(file, 0, SEEK_END) == 0);
  long length = ftell(file);
  TEST_ASSERT_TRUE(length > 0 && fseek(file, 0, SEEK_SET) == 0);
  uint8_t *bytes = malloc((size_t)length);
  TEST_ASSERT_TRUE(bytes != NULL &&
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
      TEST_ASSERT_TRUE(info.channels == 1 || info.channels == 2);
      if (reference_channels != 0U) {
        TEST_ASSERT_TRUE(reference_channels == (size_t)info.channels);
      }
      reference_channels = (size_t)info.channels;
      size_t samples = (size_t)count * reference_channels;
      TEST_ASSERT_TRUE(reference_samples + samples < 200000U);
      memcpy(reference + reference_samples, pcm, samples * sizeof(*pcm));
      reference_samples += samples;
    }
  }
  TEST_ASSERT_TRUE(reference_samples > 0U);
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
  TEST_ASSERT_TRUE(storage_music_open(strrchr(path, '/') + 1));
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
    TEST_ASSERT_TRUE(audio_fill_half(staged, &last));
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
      TEST_ASSERT_TRUE(abs(staged[i] - left) <= 1);
      TEST_ASSERT_TRUE(abs(staged[i + 1U] - right) <= 1);
    }
  }
  TEST_ASSERT_TRUE(position_q4 >= reference_frames * 4U);
  if (reference_channels == 2U) {
    /* Fixture must detect duplication or swapping. */
    TEST_ASSERT_TRUE(distinct_channels);
  }
  TEST_ASSERT_TRUE(storage_music_close());
  audio_set_speed(AUDIO_SPEED_1_0X);
}

static void check_stream(const char *path, uint8_t gain) {
  check_stream_at(path, gain, AUDIO_SPEED_1_0X);
}

static void test_position_uses_fractional_pcm_cursor(void) {
  sample_rate = 48000U;
  decoded_source_frames = 48600U;
  postprocess.input_frames = 1152U;
  postprocess.position_quarters = 552 * AUDIO_PCM_QUARTERS_PER_FRAME - 1;
  TEST_ASSERT_TRUE(audio_prepared_seconds(false) == 0U);
  ++postprocess.position_quarters;
  TEST_ASSERT_TRUE(audio_prepared_seconds(false) == 1U);
  TEST_ASSERT_TRUE(audio_prepared_seconds(true) == 1U);
  sample_rate = 0U;
  decoded_source_frames = 0U;
  audio_pcm_pipeline_reset(&postprocess);
}

static void test_vbr_header_parsing(void) {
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
  TEST_ASSERT_TRUE(audio_duration_parse_vbr_header(
      frame, sizeof(frame), 2U, 1152U, 48000U, &duration_seconds));
  TEST_ASSERT_EQUAL_UINT32(24U, duration_seconds);

  memset(frame, 0, sizeof(frame));
  frame[1] = 0xFBU;
  memcpy(frame + 36U, "VBRI", 4U);
  frame[50U] = 0x00U;
  frame[51U] = 0x00U;
  frame[52U] = 0x01U;
  frame[53U] = 0x90U;
  TEST_ASSERT_TRUE(audio_duration_parse_vbr_header(
      frame, sizeof(frame), 2U, 1152U, 48000U, &duration_seconds));
  TEST_ASSERT_EQUAL_UINT32(10U, duration_seconds);

  memset(frame, 0, sizeof(frame));
  TEST_ASSERT_FALSE(audio_duration_parse_vbr_header(
      frame, sizeof(frame), 2U, 1152U, 48000U, &duration_seconds));
}

void setUp(void) {
  filesystem_locked = filesystem_unavailable = music_file_open = false;
  read_failed = false;
  stop_ok = true;
  directory_result = FR_OK;
  directory_opens = 0U;
  library_tracks = 0U;
  retSD = 0U;
  queue_count = abort_calls = start_calls = read_calls = seek_calls = 0U;
  last_seek_offset = 0U;
  atomic_store(&state, AUDIO_STOPPED);
  audio_set_speed(AUDIO_SPEED_1_0X);
  audio_set_filter(AUDIO_FILTER_BYPASS);
  TEST_ASSERT_TRUE(audio_set_eq((audio_eq_t){0}));
  atomic_store(&speaker_enabled, true);
  TEST_ASSERT_TRUE(storage_init());
  TEST_ASSERT_TRUE(audio_init());
}
void tearDown(void) {
  if (music_file_open && music_file.handle != NULL) {
    fclose(music_file.handle);
  }
}

static void test_library_pages_filter_directory_entries(void) {
  TEST_ASSERT_TRUE(osMutexAcquire(filesystem_mutex, osWaitForever) == osOK);
  for (library_tracks = 8U; library_tracks <= 9U; ++library_tracks) {
    for (uint32_t page = 0U; page < 3U; ++page) {
      TEST_ASSERT_TRUE(storage_request(page));
      storage_scan_page();
      const storage_result_t *result = storage_result();
      size_t offset = page * STORAGE_PAGE_SIZE;
      size_t count = library_tracks - offset;
      TEST_ASSERT_TRUE(!result->error && result->page == page);
      TEST_ASSERT_TRUE(result->has_next == (count > STORAGE_PAGE_SIZE));
      TEST_ASSERT_TRUE(result->count == (result->has_next ? STORAGE_PAGE_SIZE : count));
      for (size_t i = 0U; i < result->count; ++i) {
        char name[16];
        snprintf(name, sizeof(name), "%zu.mp3", offset + i);
        TEST_ASSERT_EQUAL_STRING(name, result->names[i]);
      }
    }
  }
  TEST_ASSERT_TRUE(osMutexRelease(filesystem_mutex) == osOK);
}

static void scan_first_page(void) {
  TEST_ASSERT_EQUAL_INT(osOK, osMutexAcquire(filesystem_mutex, osWaitForever));
  TEST_ASSERT_TRUE(storage_request(0U));
  storage_scan_page();
  TEST_ASSERT_EQUAL_INT(osOK, osMutexRelease(filesystem_mutex));
}

static void test_missing_music_folder_does_not_disable_card(void) {
  directory_result = FR_NO_PATH;
  scan_first_page();
  TEST_ASSERT_TRUE(storage_result()->error);
  TEST_ASSERT_TRUE(storage_result()->folder_missing);
  TEST_ASSERT_FALSE(storage_result()->restart_required);
  TEST_ASSERT_EQUAL_UINT(0U, abort_calls);

  directory_result = FR_OK;
  library_tracks = 1U;
  scan_first_page();
  TEST_ASSERT_FALSE(storage_result()->error);
  TEST_ASSERT_EQUAL_UINT(2U, directory_opens);
  TEST_ASSERT_EQUAL_UINT(1U, storage_result()->count);
  TEST_ASSERT_EQUAL_STRING("0.mp3", storage_result()->names[0]);
}

static void test_disk_error_keeps_restart_required_on_later_scans(void) {
  directory_result = FR_DISK_ERR;
  scan_first_page();
  TEST_ASSERT_TRUE(storage_result()->error);
  TEST_ASSERT_TRUE(storage_result()->restart_required);
  TEST_ASSERT_EQUAL_UINT(1U, abort_calls);

  directory_result = FR_OK;
  scan_first_page();
  TEST_ASSERT_TRUE(storage_result()->error);
  TEST_ASSERT_TRUE(storage_result()->restart_required);
  TEST_ASSERT_EQUAL_UINT(1U, directory_opens);
  TEST_ASSERT_EQUAL_UINT(1U, abort_calls);
}

static void test_playback_settings_enforce_supported_ranges(void) {
  TEST_ASSERT_TRUE(audio_get_speed() == AUDIO_SPEED_1_0X);
  audio_set_speed(AUDIO_SPEED_0_5X);
  TEST_ASSERT_TRUE(audio_get_speed() == AUDIO_SPEED_0_5X);
  audio_set_speed(AUDIO_SPEED_0_75X);
  TEST_ASSERT_TRUE(audio_get_speed() == AUDIO_SPEED_0_75X);
  audio_set_speed(AUDIO_SPEED_1_25X);
  TEST_ASSERT_TRUE(audio_get_speed() == AUDIO_SPEED_1_25X);
  audio_set_speed(AUDIO_SPEED_1_5X);
  TEST_ASSERT_TRUE(audio_get_speed() == AUDIO_SPEED_1_5X);
  audio_set_speed(AUDIO_SPEED_2_0X);
  TEST_ASSERT_TRUE(audio_get_speed() == AUDIO_SPEED_2_0X);
  audio_set_speed(AUDIO_SPEED_COUNT);
  TEST_ASSERT_TRUE(audio_get_speed() == AUDIO_SPEED_2_0X);
  audio_set_speed(AUDIO_SPEED_1_0X);
  TEST_ASSERT_TRUE(audio_get_filter() == AUDIO_FILTER_BYPASS);
  audio_eq_t equalizer = audio_get_eq();
  TEST_ASSERT_TRUE(equalizer.bass == 0 && equalizer.mid == 0 && equalizer.treble == 0);
  audio_set_filter(AUDIO_FILTER_LOW_PASS);
  TEST_ASSERT_TRUE(audio_get_filter() == AUDIO_FILTER_LOW_PASS);
  audio_set_filter((audio_filter_t)AUDIO_FILTER_COUNT);
  TEST_ASSERT_TRUE(audio_get_filter() == AUDIO_FILTER_LOW_PASS);
  audio_set_filter(AUDIO_FILTER_BYPASS);
  TEST_ASSERT_TRUE(audio_set_eq((audio_eq_t){.bass = -12, .mid = 7, .treble = 12}));
  equalizer = audio_get_eq();
  TEST_ASSERT_TRUE(equalizer.bass == -12 && equalizer.mid == 7 &&
         equalizer.treble == 12);
  TEST_ASSERT_FALSE(audio_set_eq((audio_eq_t){.bass = 13}));
  TEST_ASSERT_TRUE(audio_set_eq((audio_eq_t){0}));
}

static void test_read_ahead_and_aligned_sector_bounce_buffer(void) {
  /* Initial read-ahead uses two four-sector requests, rather than eight
   * separate one-sector transfers. Input comparison below checks continuity. */
  TEST_ASSERT_TRUE(storage_music_open("stereo.mp3"));
  input_size = 0U;
  input_eof = false;
  TEST_ASSERT_TRUE(audio_read_input());
  TEST_ASSERT_TRUE(input_size == AUDIO_INPUT_BYTES && read_calls == 2U);
  TEST_ASSERT_TRUE(storage_music_close());

  /* Decoder buffers may be unaligned or in CPU-only RAM. Only storage's
   * aligned SRAM buffer reaches the SD driver. Sub-sector space is unused. */
  _Alignas(4) uint8_t bytes[STORAGE_READ_BYTES + 1U];
  uint8_t expected[STORAGE_READ_BYTES];
  size_t received;
  bool eof;
  TEST_ASSERT_TRUE(storage_music_open("stereo.mp3"));
  unsigned int before_read = read_calls;
  TEST_ASSERT_TRUE(storage_music_read(bytes + 1U, STORAGE_SECTOR_BYTES - 1U, &received,
                            &eof));
  TEST_ASSERT_TRUE(received == 0U && !eof && read_calls == before_read);
  TEST_ASSERT_TRUE(storage_music_read(bytes + 1U, STORAGE_READ_BYTES, &received, &eof));
  TEST_ASSERT_TRUE(received == STORAGE_READ_BYTES && !eof);
  FILE *fixture = fopen("music/stereo.mp3", "rb");
  TEST_ASSERT_TRUE(fixture != NULL);
  TEST_ASSERT_TRUE(fread(expected, 1U, sizeof(expected), fixture) == sizeof(expected));
  TEST_ASSERT_EQUAL_MEMORY(expected, bytes + 1U, sizeof(expected));
  fclose(fixture);
  TEST_ASSERT_TRUE(storage_music_close());
}

static void test_audio_commands_copy_names_bound_queue_and_toggle_speaker(void) {
  char name[] = "mono.mp3";
  TEST_ASSERT_TRUE(audio_play(name));
  name[0] = 'X';
  audio_command_t command;
  TEST_ASSERT_TRUE(osMessageQueueGet(commands, &command, NULL, 0) == osOK);
  TEST_ASSERT_EQUAL_STRING("mono.mp3", command.filename);
  TEST_ASSERT_FALSE(audio_play("../escape.mp3"));
  for (size_t i = 0; i < 4U; ++i)
    TEST_ASSERT_TRUE(audio_stop());
  TEST_ASSERT_FALSE(audio_stop());
  queue_count = 0U;
  TEST_ASSERT_TRUE(audio_get_speaker_enabled());
  TEST_ASSERT_TRUE(audio_set_speaker_enabled(false));
  TEST_ASSERT_FALSE(audio_get_speaker_enabled());
  TEST_ASSERT_TRUE(osMessageQueueGet(commands, &command, NULL, 0) == osOK);
  TEST_ASSERT_TRUE(command.type == AUDIO_COMMAND_SPEAKER && !command.speaker_enabled);
  TEST_ASSERT_TRUE(audio_set_speaker_enabled(true));
  TEST_ASSERT_TRUE(audio_get_speaker_enabled());
  TEST_ASSERT_TRUE(osMessageQueueGet(commands, &command, NULL, 0) == osOK);
  TEST_ASSERT_TRUE(command.type == AUDIO_COMMAND_SPEAKER && command.speaker_enabled);
}

static void test_filename_bounds_and_pause_without_a_filename(void) {
  char filename[STORAGE_NAME_SIZE + 1U];
  memset(filename, 'a', sizeof(filename));
  filename[0] = (char)0x82;
  memcpy(filename + sizeof(filename) - sizeof(".mp3"), ".mp3",
         sizeof(".mp3"));
  TEST_ASSERT_FALSE(audio_play(filename));
  TEST_ASSERT_FALSE(audio_play(""));
  TEST_ASSERT_FALSE(audio_play("folder\\track.mp3"));
  TEST_ASSERT_FALSE(audio_set_playing(true, "../escape.mp3"));
  TEST_ASSERT_TRUE(audio_play(filename + 1U));
  filename[1] = (char)0x82;
  TEST_ASSERT_TRUE(audio_play(filename + 1U));
  TEST_ASSERT_TRUE(audio_set_playing(false, NULL));

  audio_command_t command;
  TEST_ASSERT_EQUAL_INT(osOK, osMessageQueueGet(commands, &command, NULL, 0));
  TEST_ASSERT_EQUAL_UINT(STORAGE_NAME_SIZE - 1U, strlen(command.filename));
  TEST_ASSERT_EQUAL_INT8('a', command.filename[0]);
  TEST_ASSERT_EQUAL_INT(osOK, osMessageQueueGet(commands, &command, NULL, 0));
  TEST_ASSERT_EQUAL_STRING(filename + 1U, command.filename);
  TEST_ASSERT_EQUAL_INT(osOK, osMessageQueueGet(commands, &command, NULL, 0));
  TEST_ASSERT_EQUAL_INT(AUDIO_COMMAND_PAUSE, command.type);
}

static void test_stream_pcm_continuity_through_metadata_eof_and_volume(void) {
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
}

static void test_stream_pcm_continuity_at_non_default_speeds(void) {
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
}

static bool start_test_song(const char *filename) {
  audio_command_t command = {.type = AUDIO_COMMAND_PLAY};
  strcpy(command.filename, filename);
  return audio_start_song(&command, false);
}

static void test_seek_restarts_at_the_target_and_preserves_pause(void) {
  TEST_ASSERT_TRUE(audio_play("vbr.mp3"));
  audio_process_command();
  TEST_ASSERT_TRUE(audio_seek_seconds("vbr.mp3", 3U));
  audio_process_command();
  TEST_ASSERT_EQUAL_INT(AUDIO_PLAYING, audio_get_state());
  TEST_ASSERT_EQUAL_UINT32(3U, audio_get_position_seconds());
  TEST_ASSERT_EQUAL_UINT32(12U, audio_get_duration_seconds());
  TEST_ASSERT_EQUAL_UINT(2U, start_calls);
  TEST_ASSERT_EQUAL_UINT(1U, seek_calls);
  TEST_ASSERT_TRUE(last_seek_offset > 0U && last_seek_offset < track_bytes);
  TEST_ASSERT_EQUAL_UINT32(3U, half_position_seconds[0]);

  TEST_ASSERT_TRUE(audio_toggle_pause());
  audio_process_command();
  TEST_ASSERT_TRUE(audio_seek_seconds("vbr.mp3", 1U));
  audio_process_command();
  TEST_ASSERT_EQUAL_INT(AUDIO_PAUSED, audio_get_state());
  TEST_ASSERT_EQUAL_UINT32(1U, audio_get_position_seconds());
  TEST_ASSERT_EQUAL_UINT(2U, start_calls);
  TEST_ASSERT_EQUAL_UINT(2U, seek_calls);

  TEST_ASSERT_TRUE(audio_seek_seconds("old-track.mp3", 0U));
  audio_process_command();
  TEST_ASSERT_EQUAL_UINT32(1U, audio_get_position_seconds());
  TEST_ASSERT_EQUAL_UINT(2U, seek_calls);
  TEST_ASSERT_TRUE(audio_toggle_pause());
  audio_process_command();
  TEST_ASSERT_EQUAL_INT(AUDIO_PLAYING, audio_get_state());
  TEST_ASSERT_EQUAL_UINT(3U, start_calls);
}

static void test_start_reconfigures_i2s_between_tracks(void) {
  TEST_ASSERT_TRUE(start_test_song("stereo.mp3"));
  TEST_ASSERT_TRUE(audio_get_state() == AUDIO_PLAYING && decoded_channels == 2U);
  TEST_ASSERT_TRUE(output_sample_rate == 48000U);
  TEST_ASSERT_TRUE(audio_get_position_seconds() == 0U);
  TEST_ASSERT_TRUE(audio_get_duration_seconds() == 1U);
  TEST_ASSERT_TRUE(start_test_song("vbr.mp3"));
  TEST_ASSERT_TRUE(audio_get_state() == AUDIO_PLAYING && decoded_channels == 2U);
  TEST_ASSERT_TRUE(output_sample_rate == 48000U);
  TEST_ASSERT_TRUE(audio_get_duration_seconds() == 12U);
  TEST_ASSERT_TRUE(start_test_song("44100-stereo.mp3"));
  TEST_ASSERT_TRUE(audio_get_state() == AUDIO_PLAYING && decoded_channels == 2U);
  TEST_ASSERT_TRUE(output_sample_rate == 44100U);
  TEST_ASSERT_TRUE(start_test_song("44100.mp3"));
  TEST_ASSERT_TRUE(audio_get_state() == AUDIO_PLAYING && decoded_channels == 1U);
  TEST_ASSERT_TRUE(output_sample_rate == 44100U);
  TEST_ASSERT_TRUE(start_test_song("mono.mp3"));
  TEST_ASSERT_TRUE(audio_get_state() == AUDIO_PLAYING && decoded_channels == 1U);
  TEST_ASSERT_TRUE(output_sample_rate == 48000U);
  audio_finish(AUDIO_STOPPED);
}

static void test_rejects_unsupported_mixed_and_invalid_streams(void) {
  TEST_ASSERT_FALSE(start_test_song("32000.mp3"));
  audio_finish(AUDIO_ERROR);
  /* A new track may change rate; an active stream must retain its clock. */
  TEST_ASSERT_TRUE(start_test_song("mixed-rate.mp3"));
  bool filled = true;
  bool last = false;
  while (filled && !last) {
    filled = audio_fill_half(staged, &last);
  }
  TEST_ASSERT_TRUE(!filled && output_sample_rate == 48000U);
  audio_finish(AUDIO_ERROR);
  TEST_ASSERT_FALSE(start_test_song("invalid.mp3"));
  audio_finish(AUDIO_ERROR);
}

static void test_sd_disk_error_aborts_and_latches_until_restart(void) {
  read_failed = true;
  TEST_ASSERT_FALSE(start_test_song("mono.mp3"));
  audio_finish(AUDIO_ERROR);
  read_failed = false;
  TEST_ASSERT_TRUE(abort_calls == 1U);
  unsigned int reads_after_failure = read_calls;
  TEST_ASSERT_FALSE(storage_music_open("mono.mp3"));
  TEST_ASSERT_TRUE(read_calls == reads_after_failure);
  /* Simulate a fresh boot after the latched SD error. */
  filesystem_unavailable = false;
  TEST_ASSERT_TRUE(start_test_song("mono.mp3"));
  TEST_ASSERT_TRUE(audio_get_state() == AUDIO_PLAYING);
  audio_finish(AUDIO_FINISHED);
  TEST_ASSERT_TRUE(audio_get_state() == AUDIO_FINISHED && !music_file_open);
}

static void test_failed_stop_prevents_decoder_and_dma_buffer_reuse(void) {
  /* A failed stop must prevent decoding into a buffer DMA may still own. */
  stop_ok = false;
  unsigned int starts_before = start_calls;
  unsigned int reads_before = read_calls;
  TEST_ASSERT_FALSE(start_test_song("mono.mp3"));
  TEST_ASSERT_TRUE(start_calls == starts_before && read_calls == reads_before);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_position_uses_fractional_pcm_cursor);
  RUN_TEST(test_vbr_header_parsing);
  RUN_TEST(test_library_pages_filter_directory_entries);
  RUN_TEST(test_missing_music_folder_does_not_disable_card);
  RUN_TEST(test_disk_error_keeps_restart_required_on_later_scans);
  RUN_TEST(test_playback_settings_enforce_supported_ranges);
  RUN_TEST(test_read_ahead_and_aligned_sector_bounce_buffer);
  RUN_TEST(test_audio_commands_copy_names_bound_queue_and_toggle_speaker);
  RUN_TEST(test_filename_bounds_and_pause_without_a_filename);
  RUN_TEST(test_stream_pcm_continuity_through_metadata_eof_and_volume);
  RUN_TEST(test_stream_pcm_continuity_at_non_default_speeds);
  RUN_TEST(test_seek_restarts_at_the_target_and_preserves_pause);
  RUN_TEST(test_start_reconfigures_i2s_between_tracks);
  RUN_TEST(test_rejects_unsupported_mixed_and_invalid_streams);
  RUN_TEST(test_sd_disk_error_aborts_and_latches_until_restart);
  RUN_TEST(test_failed_stop_prevents_decoder_and_dma_buffer_reuse);
  return UNITY_END();
}
