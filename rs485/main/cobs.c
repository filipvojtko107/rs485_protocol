#include "cobs.h"
#include "protocol.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>


// Vraci 0 on success a -1 on failure
// Parametry:
// data: buffer s daty, ktere budou zmeneny (nahrazeni nul), velikost bufferu musi byt pripravena na prvni a posledni COBS sync byte (tj. velikost dat + 2)
// size: velikost bufferu s daty, max velikost PROTOCOL_FRAME_SIZE (tj. 256)
int cobs_encode(uint8_t* data, const uint16_t size)
{
    if (data == NULL || size == 0 || size > PROTOCOL_FRAME_SIZE) {
        return -1; 
    }
    
    uint8_t first_code = size + 1;  /* default: no zeros → points past all data */
    uint8_t code_pos   = 255;      /* 255 = sentinel: no in-data code slot yet */
    uint8_t code       = 1;

    for (uint16_t i = 1; i < size-1; i++) 
    {
        if (data[i] == 0x00) {
            if (code_pos == 255)
                first_code = code;       /* first zero: this is the return value */
            else
                data[code_pos] = code;    /* patch previous in-data code slot */

            code_pos = i;                /* this zero becomes the next code slot */
            code     = 1;
        } 
        else {
            code++;
        }
    }

    /* finalize last pending code slot */
    if (code_pos == 255)
        first_code = code;               /* never saw a zero */
    else
        data[code_pos] = code;
        
    data[0] = first_code;
    data[size-1] = COBS_LAST_SYN_BYTE;

    return 0;
}

// Dekoduje COBS encoded data primo v bufferu (tj. prepisuje v parametru predana data) a pripravi je k pouziti (tj. odebere prvni COBS sync byte a to left shiftem o 1 byte celeho bufferu s daty)
// Vraci velikost bufferu po dekodovani, jinak vraci -1 on failure
// Parametry:
// data: buffer s daty, ktere budou zmeneny (nahrazeni sync bytu zpet na nuly), buffer musi obsahovat na prvni a posledni COBS sync byte
// size: velikost bufferu s daty, max velikost PROTOCOL_FRAME_SIZE (tj. 256)
int cobs_decode(uint8_t* data, const uint16_t size) 
{
    // Basic parameter validation
    if (data == NULL || size == 0 || size > PROTOCOL_FRAME_SIZE) {
        return -1; 
    }

    uint16_t read_index = 0;
    uint16_t write_index = 0;

    while (read_index < size) {
        uint8_t code = data[read_index];

        // If we hit the final sync byte, break the loop
        if (code == 0x00) {
            break;
        }

        read_index++;

        // Malformed packet check: distance exceeds available data
        if ((read_index - 1 + code) > size) {
            return -1; 
        }

        // Shift data bytes to the left by copying them to write_index
        for (uint8_t i = 1; i < code; i++) {
            data[write_index++] = data[read_index++];
        }

        // Append a 0x00 byte back into the data if:
        // 1. The code block wasn't at the maximum limit (0xFF)
        // 2. The next byte isn't our end-of-frame 0x00 sync byte
        if (code < 0xFF && data[read_index] != 0x00) {
            data[write_index++] = 0x00;
        }
    }

    return write_index; // Return the new valid size of the data
}