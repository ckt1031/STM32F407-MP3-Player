#ifndef TEST_FATFS_H
#define TEST_FATFS_H
#include <stdint.h>
#include <stdio.h>
typedef unsigned int UINT;
typedef uint8_t BYTE;
typedef uint32_t DWORD;
typedef struct {
  FILE *handle;
  uint32_t size;
} FIL;
typedef struct {
  BYTE fs_type;
  DWORD n_fatent;
  DWORD csize;
} FATFS;
typedef struct {
  int unused;
} DIR;
typedef struct {
  BYTE fattrib;
  char fname[256];
} FILINFO;
typedef struct {
  int unused;
} SD_HandleTypeDef;
typedef enum {
  FR_OK,
  FR_DISK_ERR,
  FR_NOT_READY,
  FR_TIMEOUT,
  FR_NO_PATH,
  FR_NO_FILE
} FRESULT;
#define _MAX_LFN 255U
#define FA_READ 1U
#define AM_DIR 0x10U
#define FS_FAT12 1U
#define FS_FAT16 2U
#define FS_FAT32 3U
#define FS_EXFAT 4U
#define f_size(file) ((file)->size)
extern char SDPath[4];
extern BYTE retSD;
extern FATFS SDFatFS;
FRESULT f_mount(FATFS *fs, const char *path, BYTE option);
FRESULT f_open(FIL *file, const char *path, BYTE mode);
FRESULT f_read(FIL *file, void *buffer, UINT size, UINT *read_size);
FRESULT f_close(FIL *file);
FRESULT f_getfree(const char *path, DWORD *clusters, FATFS **fs);
FRESULT f_opendir(DIR *directory, const char *path);
FRESULT f_readdir(DIR *directory, FILINFO *entry);
FRESULT f_closedir(DIR *directory);
int HAL_SD_Abort(SD_HandleTypeDef *sd);
#endif
