#ifndef CAN_POC_RX_H
#define CAN_POC_RX_H

#include "can_poc_frame.h"
#include "can_poc_crc.h"

enum can_poc_rx_state_t {
    CAN_POC_RX_IDLE,
    CAN_POC_RX_STUFFED,
    CAN_POC_RX_CRC_DELIMITER,
    CAN_POC_RX_ACK_SLOT,
    CAN_POC_RX_TAIL,
    CAN_POC_RX_COMPLETE,
    CAN_POC_RX_ERROR
};

struct can_poc_rx_t {
    can_poc_rx_state_t state;

    can_poc_bits_t raw;
    can_poc_frame_t frame;

    unsigned int run;
    bool last;

    unsigned int expected_bits;
    unsigned int tail_count;
};

inline void can_poc_rx_init(can_poc_rx_t* rx) {
    *rx = can_poc_rx_t{};
    rx->state = CAN_POC_RX_IDLE;
}

// Read a field from the destuffed bit buffer.
inline uint32_t can_poc_rx_read(
    const can_poc_bits_t* bits,
    unsigned int start,
    unsigned int width) {

    uint32_t value = 0;

    for (unsigned int i = 0; i < width; i++) {
        value = (value << 1) | bits->bits[start + i];
    }

    return value;
}

inline void can_poc_rx_sample(can_poc_rx_t* rx,
                              bool bit) {

    // Wait for the dominant start-of-frame bit.
    if (rx->state == CAN_POC_RX_IDLE) {
        if (bit)
            return;

        rx->state = CAN_POC_RX_STUFFED;
    }

    switch (rx->state) {

        case CAN_POC_RX_STUFFED:

            // Remove and validate stuff bits.
            if (rx->run == 5) {
                if (bit == rx->last) {
                    rx->state = CAN_POC_RX_ERROR;
                    return;
                }

                rx->last = bit;
                rx->run = 1;

            } else {
                if (rx->raw.count >= 160) {
                    rx->state = CAN_POC_RX_ERROR;
                    return;
                }

                can_poc_append_bits(&rx->raw, bit, 1);

                if (rx->run == 0 || bit != rx->last) {
                    rx->last = bit;
                    rx->run = 1;
                } else {
                    rx->run++;
                }

                // Header is complete after 19 raw bits.
                if (rx->raw.count == 19) {
                    rx->frame.id =
                        can_poc_rx_read(&rx->raw, 1, 11);

                    rx->frame.dlc =
                        can_poc_rx_read(&rx->raw, 15, 4);

                    // Reject unsupported frame formats.
                    if (rx->raw.bits[12] ||
                        rx->raw.bits[13] ||
                        rx->frame.dlc > 8) {

                        rx->state = CAN_POC_RX_ERROR;
                        return;
                    }

                    rx->expected_bits =
                        19 + 8 * rx->frame.dlc + 15;
                }
            }

            // Wait for any required final stuff bit.
            if (rx->expected_bits != 0 &&
                rx->raw.count == rx->expected_bits &&
                rx->run != 5) {

                rx->state = CAN_POC_RX_CRC_DELIMITER;
            }

            break;

        case CAN_POC_RX_CRC_DELIMITER:

            if (!bit || can_poc_crc15(&rx->raw) != 0) {
                rx->state = CAN_POC_RX_ERROR;
                return;
            }

            // Extract the received payload.
            for (unsigned int i = 0;
                 i < rx->frame.dlc; i++) {

                rx->frame.data[i] =
                    can_poc_rx_read(&rx->raw,
                                    19 + 8 * i, 8);
            }

            rx->state = CAN_POC_RX_ACK_SLOT;
            break;

        case CAN_POC_RX_ACK_SLOT:

            // Actual ACK driving will be added later.
            rx->state = CAN_POC_RX_TAIL;
            rx->tail_count = 0;
            break;

        case CAN_POC_RX_TAIL:

            // ACK delimiter + EOF + intermission.
            if (!bit) {
                rx->state = CAN_POC_RX_ERROR;
                return;
            }

            rx->tail_count++;

            if (rx->tail_count == 11)
                rx->state = CAN_POC_RX_COMPLETE;

            break;

        default:
            break;
    }
}

#endif