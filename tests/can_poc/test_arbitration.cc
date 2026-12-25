#include <cassert>
#include <cstdio>

#include "can_poc_bus.h"
#include "can_poc_timing.h"
#include "can_poc_node.h"

static can_poc_bits_t run_bus(can_poc_node_t* nodes) {
    can_poc_bus_t bus = {};
    can_poc_timing_t timing = {};
    can_poc_bits_t observed = {};

    can_poc_bus_init(&bus);

    assert(can_poc_timing_init(
        &timing, 16000000, 125000));

    while (nodes[0].tx_active || nodes[1].tx_active) {

        assert(observed.count < 160);

        // Both nodes independently drive the bus.
        for (unsigned int i = 0; i < 2; i++) {
            can_poc_bus_drive(
                &bus, i, can_poc_node_drive(&nodes[i]));
        }

        can_poc_bus_resolve(&bus);

        while (true) {
            auto event = can_poc_timing_step(&timing);

            if (event == CAN_POC_SAMPLE) {

                bool level = can_poc_bus_sample(&bus);

                can_poc_append_bits(&observed, level, 1);

                for (unsigned int i = 0; i < 2; i++) {
                    can_poc_node_sample(&nodes[i], level);
                }
            }

            if (event == CAN_POC_BIT_END) {

                for (unsigned int i = 0; i < 2; i++) {
                    can_poc_node_end_bit(&nodes[i]);
                }

                break;
            }
        }
    }

    return observed;
}

static void check_received(
    const can_poc_node_t& node,
    const can_poc_frame_t& expected) {

    assert(node.rx.state == CAN_POC_RX_COMPLETE);

    assert(node.rx.frame.id == expected.id);
    assert(node.rx.frame.dlc == expected.dlc);

    for (unsigned int i = 0; i < expected.dlc; i++) {
        assert(node.rx.frame.data[i] == expected.data[i]);
    }
}

static void check_transmitted(
    const can_poc_node_t& node,
    const can_poc_bits_t& observed) {

    assert(node.tx_done);
    assert(node.tx_acked);
    assert(!node.tx_error);
    assert(!node.tx_lost_arbitration);

    // Verify the winning frame was not corrupted.
    assert(observed.count == node.tx.stream.count);

    for (unsigned int i = 0; i < observed.count; i++) {

        bool expected =
            i == node.tx.ack_slot ?
            0 : node.tx.stream.bits[i];

        assert(observed.bits[i] == expected);
    }
}

static void test_arbitration(
    uint16_t id_a,
    uint16_t id_b,
    unsigned int winner,
    unsigned int loss_index) {

    can_poc_node_t nodes[2] = {};

    can_poc_frame_t frames[2] = {
        {id_a, 1, {0xA5}},
        {id_b, 1, {0x5A}}
    };

    can_poc_node_init(&nodes[0]);
    can_poc_node_init(&nodes[1]);

    // Start both transmitters simultaneously.
    assert(can_poc_node_start(&nodes[0], &frames[0]));
    assert(can_poc_node_start(&nodes[1], &frames[1]));

    can_poc_bits_t observed = run_bus(nodes);

    unsigned int loser = 1 - winner;

    check_transmitted(nodes[winner], observed);

    assert(nodes[loser].tx_lost_arbitration);
    assert(nodes[loser].tx_done);
    assert(!nodes[loser].tx_error);
    assert(!nodes[loser].tx_acked);

    assert(nodes[loser].tx_index == loss_index + 1);

    // Losing node must receive the winning frame.
    check_received(nodes[loser], frames[winner]);

    printf("%c wins | ID: 0x%03X | "
           "Loss index: %u | PASS\n",
           'A' + winner,
           static_cast<unsigned int>(frames[winner].id),
           loss_index);

    // Explicitly retry the losing frame after bus idle.
    assert(can_poc_node_start(
        &nodes[loser], &frames[loser]));

    observed = run_bus(nodes);

    check_transmitted(nodes[loser], observed);
    check_received(nodes[winner], frames[loser]);

    printf("%c deferred transmission: PASS\n",
           'A' + loser);
}

int main() {

    // Node A has higher priority.
    test_arbitration(0x123, 0x321, 0, 2);

    // Node B has higher priority.
    test_arbitration(0x321, 0x123, 1, 2);

    // Arbitration after stuff bits in the identifier.
    test_arbitration(0x001, 0x000, 1, 13);

    // Test a mismatch outside the arbitration field.
    can_poc_node_t nodes[2] = {};

    can_poc_frame_t frame_a = {0x123, 1, {0xA5}};
    can_poc_frame_t frame_b = {0x123, 1, {0x25}};

    can_poc_node_init(&nodes[0]);
    can_poc_node_init(&nodes[1]);

    assert(can_poc_node_start(&nodes[0], &frame_a));
    assert(can_poc_node_start(&nodes[1], &frame_b));

    run_bus(nodes);

    assert(!nodes[0].tx_lost_arbitration);
    assert(!nodes[1].tx_lost_arbitration);

    assert(nodes[0].tx_error);
    assert(nodes[1].tx_error);

    printf("Post-arbitration error classification: PASS\n");

    printf("All CAN arbitration tests passed.\n");

    return 0;
}