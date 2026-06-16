#ifndef __PROTOCOL_H__
#define __PROTOCOL_H__
#include "globals.h"
#include <stdlib.h>
#include <stdint.h>
#define PROTOCOL_FRAME_SIZE  256u
#define PROTOCOL_FRAME_PAYLOAD_SIZE 250u
#define PROTOCOL_LOWEST_ADDRESS     0u
#define PROTOCOL_HIGHEST_ADDRESS    255u


typedef struct __attribute__((packed))
{
    uint8_t  dest_address;
    uint8_t  src_address;
    uint16_t crc;
} protocol_frame_header;

typedef enum {
    PROTOCOL_IDLE,
    PROTOCOL_WRITE,
} protocol_state_t;

typedef enum : uint64_t {
    PROTOCOL_PRIORITY_0 = 1000,
    PROTOCOL_PRIORITY_1 = 3000,
    PROTOCOL_PRIORITY_2 = 10000,
} protocol_priority_t;

typedef struct {
    uint8_t address;
    protocol_state_t state;
    uint8_t* frame;
    uart_port_t uart;
    protocol_priority_t priority;
    uint64_t timeout_delta;
    uint32_t try;
    SemaphoreHandle_t mutex;
} protocol_context_t;
typedef protocol_context_t* protocol_handle_t;

esp_err_t protocol_create(protocol_handle_t* out_handle, uart_port_t uart, uint8_t address);
esp_err_t protocol_destroy(protocol_handle_t handle);
int protocol_write(protocol_handle_t handle, const uint8_t* buffer, const size_t size, uint8_t dest_address);
int protocol_read(protocol_handle_t handle, uint8_t* buffer, const size_t size);
bool protocol_write_finished(protocol_handle_t handle);
//size_t protocol_tick(protocol_handle_t handle, uint8_t* buffer, size_t buffer_capacity);

#endif
