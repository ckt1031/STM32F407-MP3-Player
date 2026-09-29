/* FatFs adapter for minIni, based on upstream minGlue-FatFs.h. */
#ifndef ELEC3300_MININI_GLUE_H
#define ELEC3300_MININI_GLUE_H

#include <string.h>
#include <strings.h>

#include "ff.h"

#define INI_BUFFERSIZE 256
#define INI_LINETERM "\n" /* FatFs _USE_STRFUNC=2 converts LF to CRLF. */

#define INI_FILETYPE FIL
#define INI_FILEPOS FSIZE_t

#define ini_openread(path, file) \
  (f_open((file), (path), FA_READ | FA_OPEN_EXISTING) == FR_OK)
#define ini_openwrite(path, file) \
  (f_open((file), (path), FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
#define ini_close(file) (f_close(file) == FR_OK)
#define ini_read(buffer, size, file) f_gets((buffer), (size), (file))
#define ini_write(buffer, file) f_puts((buffer), (file))
#define ini_remove(path) (f_unlink(path) == FR_OK)
#define ini_tell(file, pos) (*(pos) = f_tell(file))
#define ini_seek(file, pos) (f_lseek((file), *(pos)) == FR_OK)

static inline int ini_rename(const TCHAR *source, const TCHAR *dest) {
  /* FatFs expects the destination path without a drive prefix. */
  const TCHAR *drive = strchr(dest, ':');
  return f_rename(source, drive == NULL ? dest : drive + 1) == FR_OK;
}

#endif
