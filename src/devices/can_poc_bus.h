#ifndef CAN_POC_BUS_H
#define CAN_POC_BUS_H

#include <cassert>

struct can_poc_bus_t {
    bool tx[2];
    bool level;
};

inline void can_poc_bus_init(can_poc_bus_t* bus) {
    bus->tx[0] = 1;
    bus->tx[1] = 1;
    bus->level = 1;
}

inline void can_poc_bus_drive(can_poc_bus_t* bus,
                              unsigned int node, bool bit) {
    assert(node < 2);
    bus->tx[node] = bit;
}

inline void can_poc_bus_resolve(can_poc_bus_t* bus) {
    bus->level = bus->tx[0] & bus->tx[1];
}

inline bool can_poc_bus_sample(const can_poc_bus_t* bus) {
    return bus->level;
}

#endif