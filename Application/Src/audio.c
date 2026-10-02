#include "minimp3.h"

/* CCM is CPU-only RAM: use it for decoding and the large decoder stack,
   never for buffers passed to I2S/SD DMA. These objects need no startup data.
 */
#define CPU_RAM __attribute__((section(".ccmram"), aligned(8)))
CPU_RAM mp3dec_t mp3d_decoder;
