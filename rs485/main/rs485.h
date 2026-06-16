#ifndef __RS485_H__
#define __RS485_H__
#include <driver/uart.h>
#include <stdlib.h>
#include <stdint.h>

int rs485_read(uart_port_t uart, void* buffer, size_t size, uint32_t timeout);
int rs485_write(uart_port_t uart, const void* buffer, size_t size);
bool rs485_collision(uart_port_t uart);

#endif