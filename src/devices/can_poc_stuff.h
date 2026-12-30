#ifndef CAN_POC_STUFF_H
#define CAN_POC_STUFF_H

#include "can_poc_frame.h"

inline bool can_poc_stuff(const can_poc_bits_t* in,
                         can_poc_bits_t* out) {
    if (in == out || in->count > 160)
        return false;

    out->count = 0;

    unsigned int run = 0;
    bool last = false;

    for (unsigned int i = 0; i < in->count; i++) {
        bool bit = in->bits[i];

        if (out->count >= 160)
            return false;

        can_poc_append_bits(out, bit, 1);

        if (run == 0 || bit != last) {
            last = bit;
            run = 1;
        } else {
            run++;
        }

        // Insert opposite bit after five identical bits.
        if (run == 5) {
            if (out->count >= 160)
                return false;

            last = !last;
            can_poc_append_bits(out, last, 1);
            run = 1;
        }
    }

    return true;
}

inline bool can_poc_destuff(const can_poc_bits_t* in,
                           can_poc_bits_t* out) {
    if (in == out || in->count > 160)
        return false;

    out->count = 0;

    unsigned int run = 0;
    bool last = false;

    for (unsigned int i = 0; i < in->count; i++) {
        bool bit = in->bits[i];

        if (run == 5) {
            // The next bit must be the opposite bit.
            if (bit == last)
                return false;

            last = bit;
            run = 1;
            continue;
        }

        can_poc_append_bits(out, bit, 1);

        if (run == 0 || bit != last) {
            last = bit;
            run = 1;
        } else {
            run++;
        }
    }

    // Reject a missing final stuff bit.
    return run != 5;
}

#endif