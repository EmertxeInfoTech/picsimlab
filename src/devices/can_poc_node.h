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

    return true;
}

// Determine the bit that this node drives.
inline bool can_poc_node_drive(
    const can_poc_node_t* node) {

    if (node->tx_active) {
        return node->tx.stream.bits[node->tx_index];
    }

    // Receiver acknowledges a valid frame.
    if (node->rx.state == CAN_POC_RX_ACK_SLOT)
        return 0;

    // Otherwise, release the bus.
    return 1;
}

// Sample the actual resolved CAN bus.
inline void can_poc_node_sample(
    can_poc_node_t* node, bool bus_level) {

    if (!node->tx_active) {
        can_poc_rx_sample(&node->rx, bus_level);
        return;
    }

    if (node->tx_index == node->tx.ack_slot) {

        // Transmitter checks acknowledgment.
        node->tx_acked = !bus_level;

        if (!node->tx_acked)
            node->tx_error = true;

    } else if (bus_level !=
               node->tx.stream.bits[node->tx_index]) {

        node->tx_error = true;
    }
}

// Advance transmission at the end of a bit.
inline void can_poc_node_end_bit(
    can_poc_node_t* node) {

    if (!node->tx_active)
        return;

    node->tx_index++;

    if (node->tx_error ||
        node->tx_index == node->tx.stream.count) {

        node->tx_active = false;
        node->tx_done = true;
    }
}

#endif