#include <cassert>
#include <cstdio>

#include "can_poc_bus.h"
#include "can_poc_timing.h"
#include "can_poc_node.h"

struct transfer_result_t {
    unsigned int bits;
    unsigned int ticks;
    bool ack_low;
};

static transfer_result_t run_transfer(
    can_poc_node_t* nodes,
    unsigned int sender,
    bool receiver_present,
    unsigned int bitrate) {

    can_poc_bus_t bus = {};
    can_poc_timing_t timing = {};
    transfer_result_t result = {};

    unsigned int receiver = 1 - sender;

    can_poc_bus_init(&bus);

    // Arduino Uno simulation clock.
    assert(can_poc_timing_init(
        &timing, 16000000, bitrate));

    while (nodes[sender].tx_active) {

        assert(result.bits < 160);

        bool tx_bit =
            can_poc_node_drive(&nodes[sender]);

        bool rx_bit = receiver_present ?
            can_poc_node_drive(&nodes[receiver]) : 1;

        // Both nodes drive the same CAN bus.
        can_poc_bus_drive(&bus, sender, tx_bit);
        can_poc_bus_drive(&bus, receiver, rx_bit);

        can_poc_bus_resolve(&bus);

        bool ack_slot =
            nodes[sender].tx_index ==
            nodes[sender].tx.ack_slot;

        if (ack_slot)
            assert(tx_bit == 1);
        else
            assert(rx_bit == 1);

        // Advance simulated time.
        while (true) {
            result.ticks++;

            auto event = can_poc_timing_step(&timing);

            if (event == CAN_POC_SAMPLE) {

                bool level =
                    can_poc_bus_sample(&bus);

                if (ack_slot)
                    result.ack_low = !level;

                can_poc_node_sample(
                    &nodes[sender], level);

                if (receiver_present) {
                    can_poc_node_sample(
                        &nodes[receiver], level);
                }
            }

            if (event == CAN_POC_BIT_END) {

                can_poc_node_end_bit(&nodes[sender]);

                if (receiver_present) {
                    can_poc_node_end_bit(
                        &nodes[receiver]);
                }

                result.bits++;
                break;
            }
        }
    }

    return result;
}

static void test_success(
    can_poc_node_t* nodes,
    unsigned int sender,
    const can_poc_frame_t& frame,
    unsigned int bitrate) {

    unsigned int receiver = 1 - sender;

    assert(can_poc_node_start(
        &nodes[sender], &frame));

    transfer_result_t result =
        run_transfer(nodes, sender, true, bitrate);

    // Verify the transmitter status.
    assert(nodes[sender].tx_done);
    assert(nodes[sender].tx_acked);
    assert(!nodes[sender].tx_error);
    assert(result.ack_low);

    // Verify independently received data.
    const can_poc_rx_t& rx = nodes[receiver].rx;

    assert(rx.state == CAN_POC_RX_COMPLETE);
    assert(rx.frame.id == frame.id);
    assert(rx.frame.dlc == frame.dlc);

    for (unsigned int i = 0; i < frame.dlc; i++) {
        assert(rx.frame.data[i] == frame.data[i]);
    }

    assert(result.bits ==
           nodes[sender].tx.stream.count);

    assert(result.ticks ==
           result.bits * (16000000 / bitrate));

    printf("%c -> %c | %u kbit/s | "
           "%u bits | %u ticks | ACK PASS\n",
           'A' + sender,
           'A' + receiver,
           bitrate / 1000,
           result.bits,
           result.ticks);
}

int main() {
    can_poc_node_t nodes[2] = {};

    can_poc_node_init(&nodes[0]);
    can_poc_node_init(&nodes[1]);

    can_poc_frame_t frame_a = {0x123, 1, {0xA5}};
    can_poc_frame_t frame_b = {0x321, 1, {0x5A}};

    // Bidirectional communication at 125 kbit/s.
    test_success(nodes, 0, frame_a, 125000);
    test_success(nodes, 1, frame_b, 125000);

    // Communication at 500 kbit/s.
    test_success(nodes, 0, frame_a, 500000);

    // Test missing acknowledgment.
    can_poc_node_init(&nodes[0]);
    can_poc_node_init(&nodes[1]);

    assert(can_poc_node_start(&nodes[0], &frame_a));

    transfer_result_t missing =
        run_transfer(nodes, 0, false, 125000);

    assert(!missing.ack_low);
    assert(nodes[0].tx_done);
    assert(!nodes[0].tx_acked);
    assert(nodes[0].tx_error);

    printf("Missing ACK detection: PASS\n");

    // Construct a transmission with incorrect CRC.
    can_poc_node_init(&nodes[0]);
    can_poc_node_init(&nodes[1]);

    assert(can_poc_node_start(&nodes[0], &frame_a));

    can_poc_bits_t raw = {};

    assert(can_poc_encode_body(&frame_a, &raw));

    uint16_t bad_crc = can_poc_crc15(&raw) ^ 1U;

    can_poc_append_bits(&raw, bad_crc, 15);

    assert(can_poc_stuff(&raw, &nodes[0].tx.stream));

    // Rebuild the fixed fields.
    can_poc_append_bits(&nodes[0].tx.stream, 1, 1);

    nodes[0].tx.ack_slot = nodes[0].tx.stream.count;

    can_poc_append_bits(
        &nodes[0].tx.stream, 0xFFF, 12);

    transfer_result_t corrupted =
        run_transfer(nodes, 0, true, 125000);

    assert(nodes[1].rx.state == CAN_POC_RX_ERROR);
    assert(!corrupted.ack_low);
    assert(!nodes[0].tx_acked);
    assert(nodes[0].tx_error);

    printf("Corrupted frame not acknowledged: PASS\n");

    printf("All CAN node communication tests passed.\n");

    return 0;
}