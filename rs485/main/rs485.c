#include "rs485.h"
#include "globals.h"
#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>


int rs485_read(uart_port_t uart, void* buffer, size_t size, uint32_t timeout_ms)
{
    return uart_read_bytes(uart, buffer, size, pdMS_TO_TICKS(timeout_ms));
}

int rs485_write(uart_port_t uart, const void* buffer, size_t size) 
{
    // Enable write
    ESP_ERROR_CHECK(gpio_set_level(rts, 1));

    int written = uart_write_bytes(uart, buffer, size);
    ESP_ERROR_CHECK(uart_wait_tx_done(uart, 1000));

    // Wait for echo to fully arrive
    vTaskDelay(pdMS_TO_TICKS(2));
    
    // Discard EXACTLY 'written' bytes (the echo)
    // Timeout of 5ms ensures we don't wait forever if fewer bytes exist
    uint8_t dummy[written];
    int count = 0;
    while (count < written) 
    {
        int ret = uart_read_bytes(uart, dummy, written-count, 5);
        if (ret <= 0) { break; }
        count += ret;
    }

    // Disable write
    ESP_ERROR_CHECK(gpio_set_level(rts, 0));

    return written;
}

bool rs485_collision(uart_port_t uart) 
{
    bool ret = false;
    ESP_ERROR_CHECK(uart_get_collision_flag(uart, &ret));
    return ret;
}
