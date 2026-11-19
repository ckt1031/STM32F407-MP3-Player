#include "console.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "queue.h"
#include "stm32f4xx_hal.h"
#include "task.h"

#include <stdint.h>
#include <string.h>

#define CONSOLE_CHUNK_SIZE 128U
#define CONSOLE_QUEUE_DEPTH 4U
#define CONSOLE_STACK_BYTES 1024U
#define CONSOLE_TX_TIMEOUT_MS 100U

typedef struct {
  uint16_t size;
  uint8_t data[CONSOLE_CHUNK_SIZE];
} console_chunk_t;

extern UART_HandleTypeDef huart1;

static StaticQueue_t queue_control;
static uint8_t queue_storage[CONSOLE_QUEUE_DEPTH * sizeof(console_chunk_t)];
static StaticTask_t thread_control;
static StackType_t thread_stack[CONSOLE_STACK_BYTES / sizeof(StackType_t)];
static osMessageQueueId_t queue;

static void console_task(void *argument) {
  (void)argument;
  console_chunk_t chunk;

  for (;;) {
    if (osMessageQueueGet(queue, &chunk, NULL, osWaitForever) == osOK) {
      /* Console output is best-effort. Only this task waits on the UART. */
      (void)HAL_UART_Transmit(&huart1, chunk.data, chunk.size,
                              CONSOLE_TX_TIMEOUT_MS);
    }
  }
}

bool console_init(void) {
  const osMessageQueueAttr_t queue_attributes = {
      .cb_mem = &queue_control,
      .cb_size = sizeof(queue_control),
      .mq_mem = queue_storage,
      .mq_size = sizeof(queue_storage),
  };
  const osThreadAttr_t thread_attributes = {
      .name = "Console",
      .cb_mem = &thread_control,
      .cb_size = sizeof(thread_control),
      .stack_mem = thread_stack,
      .stack_size = sizeof(thread_stack),
      .priority = osPriorityLow,
  };

  queue = osMessageQueueNew(CONSOLE_QUEUE_DEPTH, sizeof(console_chunk_t),
                            &queue_attributes);
  return queue != NULL &&
         osThreadNew(console_task, NULL, &thread_attributes) != NULL;
}

int _write(int file, const char *ptr, int len) {
  (void)file;
  if (queue == NULL) {
    return len;
  }

  int offset = 0;
  while (offset < len) {
    console_chunk_t chunk;
    size_t size = (size_t)(len - offset);
    if (size > CONSOLE_CHUNK_SIZE) {
      size = CONSOLE_CHUNK_SIZE;
    }
    chunk.size = (uint16_t)size;
    memcpy(chunk.data, ptr + offset, size);
    if (osMessageQueuePut(queue, &chunk, 0U, 0U) != osOK) {
      break;
    }
    offset += (int)size;
  }
  return len;
}
