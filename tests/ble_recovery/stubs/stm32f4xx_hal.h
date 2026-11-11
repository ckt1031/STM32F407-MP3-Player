#ifndef STM32F4XX_HAL_H
#define STM32F4XX_HAL_H
#include <stdint.h>
typedef struct {
  uint32_t unused;
} DMA_HandleTypeDef;
typedef struct {
  uint32_t error;
  void *hdmarx;
} UART_HandleTypeDef;
typedef int HAL_StatusTypeDef;
#define HAL_OK 0
#define HAL_UART_ERROR_NONE 0U
#define HAL_UART_ERROR_ORE 8U
uint32_t HAL_UART_GetError(UART_HandleTypeDef *uart);
HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_DMA(UART_HandleTypeDef *uart,
                                               uint8_t *data, uint16_t size);
HAL_StatusTypeDef HAL_UART_AbortReceive(UART_HandleTypeDef *uart);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *uart, uint8_t *data,
                                    uint16_t size, uint32_t timeout);
void test_clear_overrun(UART_HandleTypeDef *uart);
uint32_t test_dma_counter(void);
#define __HAL_UART_CLEAR_OREFLAG(uart) test_clear_overrun(uart)
#define __HAL_DMA_GET_COUNTER(handle) test_dma_counter()
#endif
