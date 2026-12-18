#ifndef CAN_POC_FRAME_H
#define CAN_POC_FRAME_H

#include <cstdint>
#include <cassert>

struct can_poc_frame_t {
    uint16_t id;
    uint8_t dlc;
    uint8_t data[8];
};

struct can_poc_bits_t {
    bool bits[160];
    unsigned int count;
};

inline void can_poc_append_bits(can_poc_bits_t* out,
                               uint32_t value,
                               unsigned int width) {
    assert(width <= 32);
    assert(out->count + width <= 160);

    for (unsigned int i = width; i > 0; i--) {
        out->bits[out->count++] =
            (value >> (i - 1)) & 1U;
    }
}

inline bool can_poc_encode_body(
    const can_poc_frame_t* frame,
    can_poc_bits_t* out) {

    out->count = 0;

    if (frame->id > 0x7FF || frame->dlc > 8)
        return false;

    can_poc_append_bits(out, 0, 1);         // SOF
    can_poc_append_bits(out, frame->id, 11);
    can_poc_append_bits(out, 0, 1);         // RTR
    can_poc_append_bits(out, 0, 1);         // IDE
    can_poc_append_bits(out, 0, 1);         // r0
    can_poc_append_bits(out, frame->dlc, 4);

    for (unsigned int i = 0; i < frame->dlc; i++) {
        can_poc_append_bits(out, frame->data[i], 8);
    }

    return true;
}

#endif