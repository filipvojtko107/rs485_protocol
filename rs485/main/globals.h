#ifndef __GLOBALS_H__
#define __GLOBALS_H__
#include <driver/gpio.h>
#include <driver/uart.h>

extern const char* TAG;

extern const gpio_num_t tx;
extern const gpio_num_t rx;
extern const gpio_num_t rts;
extern const gpio_num_t cts;

extern const uart_port_t peer_uart_num;

extern const uint8_t peer_src_address;

#endif
