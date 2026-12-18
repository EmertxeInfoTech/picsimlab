#include <cassert>
#include <cstdio>

#include "can_poc_rx.h"
#include "can_poc_wire.h"

static void test_receive(const can_poc_frame_t& frame) {
    can_poc_wire_frame_t wire = {};
    can_poc_rx_t rx = {};

    assert(can_poc_encode_wire(&frame, &wire));

    can_poc_rx_init(&rx);

    // Receiver must ignore an idle bus.
    can_poc_rx_sample(&rx, 1);
    can_poc_rx_sample(&rx, 1);

    assert(rx.state == CAN_POC_RX_IDLE);

    bool ack_ready = false;

    // Feed the receiver one bit at a time.
    for (unsigned int i = 0;
         i < wire.stream.count; i++) {

        if (rx.state == CAN_POC_RX_ACK_SLOT) {
            assert(i == wire.ack_slot);
            ack_ready = true;
        }

        can_poc_rx_sample(&rx, wire.stream.bits[i]);

        assert(rx.state != CAN_POC_RX_ERROR);
    }

    assert(ack_ready);
    assert(rx.state == CAN_POC_RX_COMPLETE);
    assert(rx.frame.id == frame.id);
    assert(rx.frame.dlc == frame.dlc);

    for (unsigned int i = 0; i < frame.dlc; i++) {
        assert(rx.frame.data[i] == frame.data[i]);
    }

    printf("ID: 0x%03X | DLC: %u | RX PASS\n",
           static_cast<unsigned int>(rx.frame.id),
           static_cast<unsigned int>(rx.frame.dlc));
}

int main() {
    can_poc_frame_t frame = {0x123, 1, {0xA5}};
    test_receive(frame);

    can_poc_frame_t empty = {0x000, 0, {}};
    test_receive(empty);

    can_poc_frame_t full = {
        0x7FF, 8,
        {0xFF, 0xFF, 0xFF, 0xFF,
         0xFF, 0xFF, 0xFF, 0xFF}
    };

    test_receive(full);

    // Frame requiring a final stuff bit after CRC.
    can_poc_frame_t boundary = {0x009, 0, {}};
    test_receive(boundary);

    printf("Final stuff bit handling: PASS\n");

    can_poc_rx_t rx = {};

    // Test six consecutive dominant bits.
    can_poc_rx_init(&rx);

    for (unsigned int i = 0; i < 6; i++)
        can_poc_rx_sample(&rx, 0);

    assert(rx.state == CAN_POC_RX_ERROR);

    printf("Stuff error detection: PASS\n");

    // Construct a frame with an incorrect CRC.
    can_poc_bits_t raw = {};
    can_poc_bits_t stuffed = {};

    assert(can_poc_encode_body(&frame, &raw));

    uint16_t bad_crc = can_poc_crc15(&raw) ^ 1U;
    can_poc_append_bits(&raw, bad_crc, 15);

    assert(can_poc_stuff(&raw, &stuffed));

    can_poc_rx_init(&rx);

    for (unsigned int i = 0; i < stuffed.count; i++) {
        can_poc_rx_sample(&rx, stuffed.bits[i]);
    }

    // Supply CRC delimiter.
    can_poc_rx_sample(&rx, 1);

    assert(rx.state == CAN_POC_RX_ERROR);

    printf("CRC error detection: PASS\n");

    // Test an invalid CRC delimiter.
    can_poc_wire_frame_t wire = {};

    assert(can_poc_encode_wire(&frame, &wire));

    wire.stream.bits[wire.ack_slot - 1] = 0;

    can_poc_rx_init(&rx);

    for (unsigned int i = 0; i < wire.stream.count; i++) {
        can_poc_rx_sample(&rx, wire.stream.bits[i]);
    }

    assert(rx.state == CAN_POC_RX_ERROR);

    printf("Delimiter error detection: PASS\n");

    printf("All CAN receiver tests passed.\n");

    return 0;
}