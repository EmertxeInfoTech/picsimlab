#include <cassert>
#include <cstdio>
#include "can_poc_bus.h"

void test_bus(can_poc_bus_t* bus,
              bool a, bool b, bool expected) {

    can_poc_bus_drive(bus, 0, a);
    can_poc_bus_drive(bus, 1, b);

    can_poc_bus_resolve(bus);

    bool result = can_poc_bus_sample(bus);

    assert(result == expected);

    printf("Node A: %d | Node B: %d | Bus: %d | PASS\n",
           a, b, result);
}

int main() {
    can_poc_bus_t bus;

    can_poc_bus_init(&bus);
    assert(can_poc_bus_sample(&bus) == 1);

    test_bus(&bus, 1, 1, 1);
    test_bus(&bus, 0, 1, 0);
    test_bus(&bus, 1, 0, 0);
    test_bus(&bus, 0, 0, 0);

    printf("All CAN bus tests passed.\n");

    return 0;
}