#include "globals.h"

const char* TAG = "test";

const gpio_num_t tx = GPIO_NUM_11;
const gpio_num_t rx = GPIO_NUM_10;
const gpio_num_t rts = GPIO_NUM_8;
const gpio_num_t cts = GPIO_NUM_9;

const uart_port_t peer_uart_num = UART_NUM_2;

// Adresa zarizeni
// TODO: zmenit si na svoji adresu
const uint8_t peer_src_address = 17;
