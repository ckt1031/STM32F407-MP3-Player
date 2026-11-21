#ifndef TEST_HAL_UART_DMA_H
#define TEST_HAL_UART_DMA_H

#include <stdbool.h>
#include <stdint.h>

void hal_uart_dma_init(void);
void hal_uart_dma_set_block_received(void (*callback)(void));
void hal_uart_dma_set_block_sent(void (*callback)(void));
int hal_uart_dma_set_baud(uint32_t baud);
void hal_uart_dma_send_block(const uint8_t *buffer, uint16_t length);
void hal_uart_dma_receive_block(uint8_t *buffer, uint16_t length);
void hal_uart_dma_set_csr_irq_handler(void (*callback)(void));
void hal_uart_dma_set_sleep(uint8_t sleep);

#endif
