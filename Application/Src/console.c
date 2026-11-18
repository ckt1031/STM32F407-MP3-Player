#include "console.h"

#include "FreeRTOS.h"
#include "app_util.h"
#include "cmsis_os2.h"
#include "queue.h"
#include "semphr.h"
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
static StaticSemaphore_t completion_control;
static StaticTask_t thread_control;
static StackType_t thread_stack[CONSOLE_STACK_BYTES / sizeof(StackType_t)];
static osMessageQueueId_t queue;
static osSemaphoreId_t completion;

static void console_task(void *argument) {
  (void)argument;
  console_chunk_t chunk;

  for (;;) {
    // Wait forever until we get printf message to send.
    if (osMessageQueueGet(queue, &chunk, NULL, osWaitForever) != osOK) {
      continue;
    }

    /* Discard a completion that raced with the preceding timeout. */
    (void)osSemaphoreAcquire(completion, 0U);

    if (HAL_UART_Transmit_IT(&huart1, chunk.data, chunk.size) == HAL_OK &&
        osSemaphoreAcquire(completion,
                           APP_MS_TO_TICKS(CONSOLE_TX_TIMEOUT_MS)) != osOK) {
      /* The stack buffer remains owned by HAL until abort has completed. */
      (void)HAL_UART_AbortTransmit(&huart1);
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
  const osSemaphoreAttr_t completion_attributes = {
      .cb_mem = &completion_control,
      .cb_size = sizeof(completion_control),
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
  completion = osSemaphoreNew(1U, 0U, &completion_attributes);
  if (queue == NULL || completion == NULL) {
    return false;
  }
  return osThreadNew(console_task, NULL, &thread_attributes) != NULL;
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart) {
  if (uart == &huart1) {
    // Release the semaphore to signal that the transmission is completeZ
    (void)osSemaphoreRelease(completion);
  }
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
