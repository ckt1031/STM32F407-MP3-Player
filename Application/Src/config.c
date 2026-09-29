#include "config.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "fatfs.h"
#include "minIni.h"

#define CONFIG_PATH "config.ini"

static volatile Config config = {.volume = 25};

volatile Config *config_ref(void) { return &config; }

static bool read_volume(int *volume) {
  char value[16];
  if (ini_gets("audio", "volume", "", value, sizeof(value), CONFIG_PATH) == 0) {
    return false;
  }

  char *end;
  long parsed = strtol(value, &end, 10);
  if (end == value || *end != '\0' || parsed < 0 || parsed > 100) {
    return false;
  }
  *volume = (int)parsed;
  return true;
}

void config_load(void) {
  FRESULT result = f_mount(&SDFatFS, SDPath, 1);
  if (result != FR_OK) {
    printf("Config mount failed: FatFs %d\r\n", result);
    return;
  }

  int volume;
  if (read_volume(&volume)) {
    config.volume = volume;
  }
}

void config_save(void) {
  FRESULT result = f_mount(&SDFatFS, SDPath, 1);
  if (result != FR_OK) {
    printf("Config mount failed: FatFs %d\r\n", result);
    return;
  }

  int volume = config.volume;
  int saved_volume;
  if (!ini_putl("audio", "volume", volume, CONFIG_PATH) ||
      !read_volume(&saved_volume) || saved_volume != volume) {
    printf("Config save failed\r\n");
  }
}
