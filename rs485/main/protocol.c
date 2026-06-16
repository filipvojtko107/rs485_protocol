#include "protocol.h"
#include "rs485.h"
#include "cobs.h"
#include <esp_random.h>
#include <esp_timer.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_rom_crc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t PROTOCOL_ACK = 0x00u;
static const uint8_t PROTOCOL_NACK = 0xFFu;
#define PROTOCOL_RETRANSMIT_ATTEMPTS 3u
#define PROTOCOL_ACK_TIMEOUT    1000u


uint32_t protocol_random_timeout() {
    return esp_random() & ((1 << 10) - 1);
}

esp_err_t protocol_create(protocol_handle_t* out_handle, uart_port_t uart, uint8_t address) 
{
    protocol_handle_t ctx = (protocol_handle_t) calloc(1, sizeof(protocol_context_t));
    if (ctx == NULL)
        return ESP_ERR_NO_MEM;

    *ctx = (protocol_context_t) {
        .address = address,
        .state = PROTOCOL_IDLE,
        .uart = uart,
        .try = 0,
        .mutex = NULL,
    };

    ctx->frame = (uint8_t*) calloc(PROTOCOL_FRAME_SIZE, 1);
    if (ctx->frame == NULL) {
        free(ctx);
        return ESP_ERR_NO_MEM;
    }

    ctx->mutex = xSemaphoreCreateMutex();
    if (ctx->mutex == NULL) 
    {
        free(ctx->frame);
        free(ctx);
        return ESP_FAIL;
    }

    *out_handle = ctx;

    return ESP_OK;
}

esp_err_t protocol_destroy(protocol_handle_t handle) 
{
    if (handle->state != PROTOCOL_IDLE)
        return ESP_ERR_INVALID_ARG;

    free(handle->frame);
    free(handle);
    return ESP_OK;
}

int protocol_read(protocol_handle_t handle, uint8_t* buffer, const size_t size)
{
    if (size > PROTOCOL_FRAME_PAYLOAD_SIZE) {
        ESP_LOGE(TAG, "Buffer size too big!\n");
        return -1;
    }

    //printf("Acquiring read mutex...\n");
    xSemaphoreTake(handle->mutex, portMAX_DELAY);
    //printf("Read mutex acquired\n");
    int ret = -1;
    const uint8_t* frame_payload = NULL;
    int payload_len = 0;

    for (handle->try = 0; handle->try < PROTOCOL_RETRANSMIT_ATTEMPTS;)
    {
        // Precteni dat
        const int read_ret = rs485_read(handle->uart, handle->frame, PROTOCOL_FRAME_SIZE, 0);
        if (read_ret == 0) {
            // Aktualne zadna data k precteni - vratit se z funkce
            ret = 0;
            goto end;
        }
        else if (read_ret == -1) {
            ESP_LOGE(TAG, "Failed to receive data!\n");
            goto end;
        }

        // COBS decode
        int new_frame_len = 0;
        if ((new_frame_len = cobs_decode(handle->frame, read_ret)) == -1) 
        {
            ESP_LOGE(TAG, "Failed to COBS decode!\n");
            goto end;
        }

        // Pomocne promenne (frame_header, frame_payload, payload_len)
        protocol_frame_header frame_header = {0};
        memcpy(&frame_header, handle->frame, sizeof(protocol_frame_header));
        frame_payload = handle->frame+sizeof(protocol_frame_header);
        payload_len = new_frame_len-sizeof(protocol_frame_header);
        
        // Kontrola adresy
        if (frame_header.dest_address != handle->address)
        {
            ret = 0;
            ESP_LOGW(TAG, "Received data of different address - skipping\n");
            goto end;
        }

        // CRC
        const uint16_t crc = esp_rom_crc16_le(0, frame_payload, payload_len);
        if (crc != frame_header.crc)
        {
            // Odeslani NACK
            handle->try++;
            ret = -1;
            ESP_LOGW(TAG, "CRC does not match - sending NACK\n");
            if (rs485_write(handle->uart, &PROTOCOL_NACK, 1) == -1) {
                ESP_LOGE(TAG, "Failed to send NACK!\n");
            }
        }
        else
        {
            // Odeslani ACK
            if (rs485_write(handle->uart, &PROTOCOL_ACK, 1) == -1) 
            {
                ret = -1;
                ESP_LOGE(TAG, "Failed to send ACK!\n");
                goto end;
            }
            break;
        }
    }

    if (handle->try == PROTOCOL_RETRANSMIT_ATTEMPTS) 
    {
        ESP_LOGW(TAG, "Retransmission attempts reached!\n");
        ret = -1;
        goto end;
    }

    // Nakopirovani prijatych dat a ocisteni hlavicky
    int final_payload_len = payload_len;
    if (size < payload_len) {
        final_payload_len = size;
        ESP_LOGW(TAG, "Buffer too small to receive frame payload!\n");
    }
    memcpy(buffer, frame_payload, final_payload_len);
    ret = final_payload_len;  // Nakopirovani delky dat do navratove hodnoty

end:
    handle->state = PROTOCOL_IDLE;
    xSemaphoreGive(handle->mutex);
    return ret;
}

// Vola se z protocol_write()
int protocol_send(protocol_handle_t handle, const uint8_t* buffer, const size_t size)
{
    if (rs485_write(handle->uart, buffer, size) == -1) 
    {
        ESP_LOGE(TAG, "Failed to send data\n");
        return -1;
    }

    if (rs485_collision(handle->uart)) 
    {
        ESP_LOGW(TAG, "Collision occured!\n");
        vTaskDelay(pdMS_TO_TICKS(protocol_random_timeout()));
        return -1;
    }

    return 0;
}


int protocol_write(protocol_handle_t handle, const uint8_t* buffer, const size_t size, uint8_t dest_address) 
{
    //printf("Acquiring write mutex...\n");
    xSemaphoreTake(handle->mutex, portMAX_DELAY);
    //printf("Write mutex acquired\n");
    int ret = -1;
            
    handle->state = PROTOCOL_WRITE;

    // Congestion avoidance :))
    //printf("Congestion avoidance...\n");
    uint8_t temp;
    int read_ret;
    while ((read_ret = rs485_read(handle->uart, &temp, 1, 0)) > 0){
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    if (read_ret == -1) {
        ESP_LOGE(TAG, "Congestion avoidance failed!\n");
        goto end;
    }
    //printf("Bus is free\n");

    // Vytvoreni frame hlavicky
    protocol_frame_header frame_header = {
        .dest_address = dest_address,
        .src_address = handle->address,
    };
    frame_header.crc = esp_rom_crc16_le(0, buffer, size);

    // Vytvoreni framu
    const size_t frame_size = size+sizeof(protocol_frame_header)+2;
    memcpy(handle->frame+1, &frame_header, sizeof(protocol_frame_header));
    memcpy(handle->frame+sizeof(protocol_frame_header)+1, buffer, size);

    // COBS encode
    if (cobs_encode(handle->frame, frame_size) == -1) {
        ESP_LOGE(TAG, "Failed to COBS encode!\n");
        goto end;
    }

    for (handle->try = 0; handle->try < PROTOCOL_RETRANSMIT_ATTEMPTS;)
    {
        // Odeslani framu
        if ((ret = protocol_send(handle, handle->frame, frame_size)) == -1) {
            continue;  // Kolize - zkousim znova odeslat
        }

        // Prijeti ACK/NACK
        uint8_t ack_nack;
        int ack_nack_ret = rs485_read(handle->uart, &ack_nack, 1, PROTOCOL_ACK_TIMEOUT);
        // ACK
        if (ack_nack == PROTOCOL_ACK) {
            ESP_LOGI(TAG, "Received ACK!\n");
            break;
        }
        // NACK
        else if (ack_nack == PROTOCOL_NACK) 
        {
            handle->try++;
            ESP_LOGW(TAG, "Received NACK!\n");
            vTaskDelay(pdMS_TO_TICKS(25));
            continue;  // Retransmission vsech dat
        }
        // ACK/NACK timeout vyprsel
        else if (ack_nack_ret == 0)
        {
            handle->try++;
            ESP_LOGW(TAG, "ACK/NACK timer expired!\n");
            vTaskDelay(pdMS_TO_TICKS(25));
            continue;  // Retransmission vsech dat
        }
        else if (ack_nack_ret > 0 && ack_nack != PROTOCOL_ACK && ack_nack != PROTOCOL_NACK)
        {
            handle->try++;
            ESP_LOGW(TAG, "ACK/NACK havent been received! (%d)\n", ack_nack);
            vTaskDelay(pdMS_TO_TICKS(25));
            continue;  // Retransmission vsech dat
        }
        else if (ack_nack_ret == -1) 
        {
            ret = -1;
            ESP_LOGE(TAG, "ACK/NACK failed to receive!\n");
            goto end;
        }
    }

    if (handle->try == PROTOCOL_RETRANSMIT_ATTEMPTS) {
        ESP_LOGW(TAG, "Receiving attempts reached!\n");
        ret = -1;
    }

end:
    handle->state = PROTOCOL_IDLE;
    xSemaphoreGive(handle->mutex);
    return ret;
}

bool protocol_write_finished(protocol_handle_t handle) {
    return handle->state == PROTOCOL_IDLE;
}


/*
size_t protocol_tick(protocol_handle_t handle, uint8_t* buffer, size_t buffer_capacity) 
{
    uint64_t now = esp_timer_get_time();
    int read = rs485_read(handle->uart, buffer, buffer_capacity, 0);

    assert(read >= 0);

    if (read > 0) {
        handle->last_activity = now;
        return read;
    }

    if (handle->state == PROTOCOL_IDLE)
        return 0;

    assert(handle->state == PROTOCOL_PENDING_WRITE);

    if (handle->last_activity + handle->timeout_delta > now)
        return 0;

    rs485_write(handle->uart, handle->buffer, handle->size);
    handle->last_activity = esp_timer_get_time();

    if (rs485_collision(handle->uart)) {
        handle->timeout_delta += protocol_random_timeout();
        handle->try++;
        ESP_LOGW(TAG, "Collision occured on try %lu, next try after %llu", handle->try, handle->timeout_delta);
    } else {
        handle->state = PROTOCOL_IDLE;
    }

    return 0;
}
*/
