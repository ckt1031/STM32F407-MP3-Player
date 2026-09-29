#include "config.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fatfs.h"

#define CONFIG_PATH "config.ini"

static volatile Config config = {.volume = 25};

volatile Config *config_ref(void) { return &config; }

static char *trim(char *text) {
  while (isspace((unsigned char)*text)) {
    text++;
  }

  char *end = text + strlen(text);
  while (end > text && isspace((unsigned char)end[-1])) {
    *--end = '\0';
  }
  return text;
}

void config_load(void) {
  FRESULT result = f_mount(&SDFatFS, SDPath, 1);
  if (result != FR_OK) {
    printf("Config mount failed: FatFs %d\r\n", result);
    return;
  }

  FIL file;
  result = f_open(&file, CONFIG_PATH, FA_READ);
  if (result == FR_NO_FILE) {
    return;
  }
  if (result != FR_OK) {
    printf("Config open failed: FatFs %d\r\n", result);
    return;
  }

  char line[96];
  bool in_audio_section = false;
  while (f_gets(line, sizeof(line), &file) != NULL) {
    char *entry = trim(line);
    if (*entry == '[') {
      in_audio_section = strcmp(entry, "[audio]") == 0;
      continue;
    }
    if (!in_audio_section || *entry == ';' || *entry == '#') {
      continue;
    }

    char *equals = strchr(entry, '=');
    if (equals == NULL) {
      continue;
    }
    *equals = '\0';
    if (strcmp(trim(entry), "volume") != 0) {
      continue;
    }

    char *value = trim(equals + 1);
    char *end;
    long volume = strtol(value, &end, 10);
    end = trim(end);
    if (end != value && volume >= 0 && volume <= 100 &&
        (*end == '\0' || *end == ';' || *end == '#')) {
      config.volume = (int)volume;
    }
  }

  result = f_close(&file);
  if (result != FR_OK) {
    printf("Config close failed: FatFs %d\r\n", result);
  }
}

void config_save(void) {
  FRESULT result = f_mount(&SDFatFS, SDPath, 1);
  if (result != FR_OK) {
    printf("Config mount failed: FatFs %d\r\n", result);
    return;
  }

  FIL file;
  result = f_open(&file, CONFIG_PATH, FA_CREATE_ALWAYS | FA_WRITE);
  if (result != FR_OK) {
    printf("Config open failed: FatFs %d\r\n", result);
    return;
  }

  char text[32];
  int length =
      snprintf(text, sizeof(text), "[audio]\nvolume=%d\n", config.volume);
  if (length < 0 || length >= (int)sizeof(text)) {
    f_close(&file);
    return;
  }
  UINT written = 0;
  result = f_write(&file, text, (UINT)length, &written);
  FRESULT close_result = f_close(&file);
  if (result == FR_OK) {
    result = close_result;
  }
  if (result != FR_OK || written != (UINT)length) {
    printf("Config save failed: FatFs %d, wrote %u/%d\r\n", result,
           (unsigned int)written, length);
  }
}
