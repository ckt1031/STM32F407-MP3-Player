#include "minimp3.h"

/* CCM is CPU-only RAM: use it for decoder state, never for buffers passed to
   I2S/SD DMA. Startup does not clear .ccmram, so initialize_app() zeroes the
   decoder before mp3dec_init().
 */
#define CPU_RAM __attribute__((section(".ccmram"), aligned(8)))
CPU_RAM mp3dec_t mp3d_decoder;
