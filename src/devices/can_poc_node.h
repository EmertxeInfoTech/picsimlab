#ifndef CAN_POC_NODE_H
#define CAN_POC_NODE_H

#include "can_poc_wire.h"
#include "can_poc_rx.h"

struct can_poc_node_t {
    can_poc_wire_frame_t tx;
    can_poc_rx_t rx;

    unsigned int tx_index;

    bool tx_active;
    bool tx_done;
    bool tx_acked;
    bool tx_error;
    bool tx_lost_arbitration;
};

inline void can_poc_node_init(can_poc_node_t* node) {
    *node = can_poc_node_t{};
    can_poc_rx_init(&node->rx);
}

inline bool can_poc_node_start(
    can_poc_node_t* node,
    const can_poc_frame_t* frame) {

    if (node->tx_active)
        return false;

    if (node->rx.state != CAN_POC_RX_IDLE &&
        node->rx.state != CAN_POC_RX_COMPLETE)
        return false;

    if (!can_poc_encode_wire(frame, &node->tx))
        return false;

    can_poc_rx_init(&node->rx);

    node->tx_index = 0;
    node->tx_active = true;
    node->tx_done = false;
    node->tx_acked = false;
    node->tx_error = false;
    node->tx_lost_arbitration = false;

    return true;
}

inline bool can_poc_node_drive(
    const can_poc_node_t* node) {

    if (node->tx_active)
        return node->tx.stream.bits[node->tx_index];

    if (node->rx.state == CAN_POC_RX_ACK_SLOT)
        return 0;

    return 1;
}

inline void can_poc_node_sample(
    can_poc_node_t* node, bool bus_level) {

    if (!node->tx_active) {

        // Re-arm reception when a new frame starts.
        if (node->rx.state == CAN_POC_RX_COMPLETE &&
            !bus_level) {

            can_poc_rx_init(&node->rx);
        }

        can_poc_rx_sample(&node->rx, bus_level);
        return;
    }

    bool tx_bit =
        node->tx.stream.bits[node->tx_index];

    // Detect an identifier bit, excluding stuff bits.
    bool arbitration_bit =
        node->rx.state == CAN_POC_RX_STUFFED &&
        node->rx.raw.count >= 1 &&
        node->rx.raw.count <= 11 &&
        node->rx.run != 5;

    // Monitor the received prefix during arbitration.
    // Preserve it if this transmitter loses.
    if (node->rx.raw.count < 13) {
        can_poc_rx_sample(&node->rx, bus_level);
    }

    // Recessive transmitted, dominant observed.
    if (arbitration_bit && tx_bit && !bus_level) {
        node->tx_lost_arbitration = true;
        return;
    }

    // Check acknowledgment.
    if (node->tx_index == node->tx.ack_slot) {

        node->tx_acked = !bus_level;

        if (!node->tx_acked)
            node->tx_error = true;

    } else if (bus_level != tx_bit) {

        // Mismatch outside arbitration is an error.
        node->tx_error = true;
    }
}

inline void can_poc_node_end_bit(
    can_poc_node_t* node) {

    if (!node->tx_active)
        return;

    node->tx_index++;

    if (node->tx_lost_arbitration) {
        node->tx_active = false;
        node->tx_done = true;

        // Do not reset RX.
        // Continue receiving the winning frame.
        return;
    }

    if (node->tx_error ||
        node->tx_index == node->tx.stream.count) {

        node->tx_active = false;
        node->tx_done = true;

        if (node->tx_error) {
            node->rx.state = CAN_POC_RX_ERROR;
        } else {
            can_poc_rx_init(&node->rx);
        }
    }
}

#endif