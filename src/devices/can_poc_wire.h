#ifndef CAN_POC_WIRE_H
#define CAN_POC_WIRE_H

#include "can_poc_frame.h"
#include "can_poc_crc.h"
#include "can_poc_stuff.h"

struct can_poc_wire_frame_t {
    can_poc_bits_t stream;
    unsigned int ack_slot;
};

inline bool can_poc_encode_wire(
    const can_poc_frame_t* frame,
    can_poc_wire_frame_t* out) {

    out->stream.count = 0;
    out->ack_slot = 0;

    can_poc_bits_t raw = {};

    // Encode SOF, arbitration, control and data.
    if (!can_poc_encode_body(frame, &raw))
        return false;

    // Calculate and append CRC-15.
    uint16_t crc = can_poc_crc15(&raw);
    can_poc_append_bits(&raw, crc, 15);

    // Apply bit stuffing from SOF through CRC.
    if (!can_poc_stuff(&raw, &out->stream))
        return false;

    // Reserve space for the fixed fields.
    if (out->stream.count + 13 > 160)
        return false;

    // CRC delimiter.
    can_poc_append_bits(&out->stream, 1, 1);

    // Store the position of the ACK slot.
    out->ack_slot = out->stream.count;

    // ACK slot: transmitter releases the bus.
    can_poc_append_bits(&out->stream, 1, 1);

    // ACK delimiter.
    can_poc_append_bits(&out->stream, 1, 1);

    // End of frame: seven recessive bits.
    can_poc_append_bits(&out->stream, 0x7F, 7);

    // Intermission: three recessive bits.
    can_poc_append_bits(&out->stream, 0x07, 3);

    return true;
}

#endif