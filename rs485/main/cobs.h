#ifndef __COBS_H__
#define __COBS_H__
#include <stdint.h>

#define COBS_LAST_SYN_BYTE 0x00u

int cobs_encode(uint8_t* data, const uint16_t size);
int cobs_decode(uint8_t* data, const uint16_t size);

#endif