#include "esp_at.h"

#include "main.h"
#include "stm32f4xx_hal.h"
#include <string.h>

#define ESP_AT_RESPONSE_TIMEOUT_MS 500U
#define ESP_AT_LINE_CAPACITY 16U

extern UART_HandleTypeDef huart2;

static bool esp_at_send_command(const char *command, uint32_t timeout_ms) {
  char line[ESP_AT_LINE_CAPACITY];
  size_t line_length = 0U;
  uint8_t stale_byte;
  uint32_t started;

  /* Ignore any delayed response left by the previous command. */
  while (HAL_UART_Receive(&huart2, &stale_byte, 1U, 0U) == HAL_OK) {
  }

  if (HAL_UART_Transmit(&huart2, (uint8_t *)command, strlen(command), 100U) !=
      HAL_OK) {
    return false;
  }

  started = HAL_GetTick();
  while ((uint32_t)(HAL_GetTick() - started) < timeout_ms) {
    uint8_t byte;
    if (HAL_UART_Receive(&huart2, &byte, 1U, 20U) != HAL_OK) {
      continue;
    }

    if (byte == '\n') {
      if (line_length == 2U && memcmp(line, "OK", 2U) == 0) {
        return true;
      }
      if (line_length == 5U && memcmp(line, "ERROR", 5U) == 0) {
        return false;
      }
      line_length = 0U;
    } else if (byte != '\r') {
      if (line_length < sizeof(line)) {
        line[line_length++] = (char)byte;
      } else {
        line_length = 0U;
      }
    }
  }

  return false;
}

bool esp_at_check_connection(void) {
  return esp_at_send_command("AT\r\n", ESP_AT_RESPONSE_TIMEOUT_MS);
}
