#include "globals.h"
#include "rs485.h"
#include "protocol.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_err.h>
#include <esp_log.h>
#include <bootloader_random.h>
#include <esp_vfs_dev.h>
#include <driver/uart_vfs.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define BUF_SIZE        1024u

static protocol_handle_t protocol;


void config(void) 
{
    bootloader_random_enable();

    // UART0 (stdin, stdout) setup
    uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
    
    // tell VFS to use UART driver for stdin/stdout
    uart_vfs_dev_use_driver(UART_NUM_0);

    // disable buffering on stdin/stdout
    setvbuf(stdin,  NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);


    // UART2 (rs485) setup
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_EVEN,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    };

    ESP_ERROR_CHECK(uart_driver_install(peer_uart_num, BUF_SIZE /* rx_buf */, 0 /* tx_buf */, 0 /* EQ size */, NULL /* EQ handle */, 0 /* intr_flags */));
    ESP_ERROR_CHECK(uart_param_config(peer_uart_num, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(peer_uart_num, tx, rx, rts, cts));
    ESP_ERROR_CHECK(uart_set_mode(peer_uart_num, UART_MODE_RS485_COLLISION_DETECT));

    gpio_reset_pin(rts);
    gpio_set_direction(rts, GPIO_MODE_OUTPUT);

    gpio_reset_pin(cts);
    gpio_set_direction(cts, GPIO_MODE_OUTPUT);

    // Enable reading
    gpio_set_level(cts, 0);
}


// Cteni z koznole a zapis na rs485
void user_input_task(void *pvParameters) 
{
    char dest_address_str[10] = {0};
    int dest_address;
    char* data = (char*)calloc(PROTOCOL_FRAME_PAYLOAD_SIZE, 1);
    
    while (1) 
    {
        // Destination address
        printf("Destination address: ");
        fgets(dest_address_str, sizeof(dest_address_str), stdin);
        dest_address_str[strcspn(dest_address_str, "\n")] = '\0';
        printf("\n");
        if (strlen(dest_address_str) == 0) { continue; }

        dest_address = atoi(dest_address_str);
        if (dest_address < (int)PROTOCOL_LOWEST_ADDRESS || 
            dest_address > PROTOCOL_HIGHEST_ADDRESS) 
        {
            fprintf(stderr, "Invalid address!\n");
            continue;
        }

        // Data
        printf("Data: ");
        fgets(data, PROTOCOL_FRAME_PAYLOAD_SIZE, stdin);
        data[strcspn(data, "\n")] = '\0';
        printf("\n");
        if (strlen(data) == 0) { continue; }

        if (protocol_write(protocol, (const uint8_t*)data, 
            strlen(data), (uint8_t)dest_address) != -1) 
        {
            printf("Sent to %d: %s\n", (int)dest_address, data);
        }

        printf("\n");
    }

    free(data);
}

void app_main(void)
{
    config();
    ESP_ERROR_CHECK(protocol_create(&protocol, peer_uart_num, peer_src_address));
    xTaskCreate(user_input_task, "user_input_task",  4096 /*stack size*/, NULL,  8 /*priority*/, NULL);

    int read_ret;
    char* data = (char*)calloc(PROTOCOL_FRAME_PAYLOAD_SIZE+1, 1);
    while (true)
    {                
        read_ret = protocol_read(protocol, (uint8_t*)data, PROTOCOL_FRAME_PAYLOAD_SIZE);
        if (read_ret > 0) 
        {
            data[read_ret] = '\0';
            printf("Received: %s\n", data);
        }

        vTaskDelay(2);
    }

    free(data);
}
