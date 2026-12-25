#include <cassert>
#include <cstdio>

#include "can_poc_wire.h"

static void test_wire(const can_poc_frame_t& frame) {
    can_poc_wire_frame_t wire = {};

    assert(can_poc_encode_wire(&frame, &wire));

    unsigned int stuffed_count = wire.ack_slot - 1;

    // Verify size of the fixed fields.
    assert(wire.stream.count == stuffed_count + 13);

    // Check CRC delimiter, ACK slot, ACK delimiter,
    // EOF and intermission.
    for (unsigned int i = stuffed_count;
         i < wire.stream.count; i++) {
        assert(wire.stream.bits[i] == 1);
    }

    // Extract the stuffed region for verification.
    can_poc_bits_t stuffed = wire.stream;
    stuffed.count = stuffed_count;

    can_poc_bits_t recovered = {};

    assert(can_poc_destuff(&stuffed, &recovered));

    // Verify CRC after destuffing.
    assert(can_poc_crc15(&recovered) == 0);

    // Verify recovered frame body.
    can_poc_bits_t original = {};

    assert(can_poc_encode_body(&frame, &original));

    assert(recovered.count == original.count + 15);

    for (unsigned int i = 0; i < original.count; i++) {
        assert(recovered.bits[i] == original.bits[i]);
    }

    printf("ID: 0x%03X | DLC: %u | PASS\n",
           static_cast<unsigned int>(frame.id),
           static_cast<unsigned int>(frame.dlc));
}

int main() {
    can_poc_frame_t frame = {0x123, 1, {0xA5}};
    can_poc_wire_frame_t wire = {};

    assert(can_poc_encode_wire(&frame, &wire));

    assert(wire.stream.count == 57);
    assert(wire.ack_slot == 45);

    printf("Total transmission bits: %u\n",
           wire.stream.count);

    printf("ACK slot index: %u\n", wire.ack_slot);

    test_wire(frame);

    // Minimum payload.
    can_poc_frame_t empty = {0x000, 0, {}};
    test_wire(empty);

    // Maximum payload.
    can_poc_frame_t full = {
        0x7FF, 8,
        {0xFF, 0xFF, 0xFF, 0xFF,
         0xFF, 0xFF, 0xFF, 0xFF}
    };

    test_wire(full);

    // Invalid frames must be rejected.
    frame.id = 0x800;
    assert(!can_poc_encode_wire(&frame, &wire));

    frame.id = 0x123;
    frame.dlc = 9;
    assert(!can_poc_encode_wire(&frame, &wire));

    printf("Invalid frame rejection: PASS\n");
    printf("All CAN wire frame tests passed.\n");

    return 0;
}