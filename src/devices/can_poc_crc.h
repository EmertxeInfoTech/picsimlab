#ifndef CAN_POC_CRC_H
#define CAN_POC_CRC_H

#include "can_poc_frame.h"

inline uint16_t can_poc_crc15(const can_poc_bits_t* bits) {
    uint16_t crc = 0;

    for (unsigned int i = 0; i < bits->count; i++) {
        bool feedback = bits->bits[i] ^ ((crc >> 14) & 1U);

        crc = (crc << 1) & 0x7FFF;

        if (feedback)
            crc ^= 0x4599;
    }

    return crc;
}

#endif