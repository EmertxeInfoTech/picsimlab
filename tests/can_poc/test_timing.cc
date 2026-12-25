#include <cassert>
#include <cstdio>

#include "can_poc_bus.h"
#include "can_poc_timing.h"

int main() {
    can_poc_bus_t bus;
    can_poc_timing_t timing;

    can_poc_bus_init(&bus);

    assert(can_poc_timing_init(
        &timing, 16000000, 125000));

    assert(timing.ticks_per_bit == 128);
    assert(timing.sample_tick == 96);

    printf("Ticks per bit: %u\n", timing.ticks_per_bit);
    printf("Sample tick: %u\n", timing.sample_tick);

    bool bits[] = {1, 0, 1, 0};

    for (bool bit : bits) {
        can_poc_bus_drive(&bus, 0, bit);
        can_poc_bus_drive(&bus, 1, 1);
        can_poc_bus_resolve(&bus);

        for (uint32_t i = 1; i <= timing.ticks_per_bit; i++) {
            can_poc_event_t event =
                can_poc_timing_step(&timing);

            if (i == timing.sample_tick) {
                assert(event == CAN_POC_SAMPLE);
                assert(can_poc_bus_sample(&bus) == bit);

                printf("TX: %d | RX: %d | Tick: %u | PASS\n",
                       bit, can_poc_bus_sample(&bus), i);
            }
            else if (i == timing.ticks_per_bit) {
                assert(event == CAN_POC_BIT_END);
            }
            else {
                assert(event == CAN_POC_NONE);
            }
        }
    }
    struct timing_case_t {
        uint32_t clock;
        uint32_t bitrate;
        uint32_t ticks;
        uint32_t sample;
    };

    const timing_case_t cases[] = {
        {16000000, 125000, 128, 96},
        {16000000, 500000, 32, 24},
        {5000000,  125000, 40, 30},
        {5000000,  500000, 10, 8},
        {4000000,  125000, 32, 24},
        {4000000,  500000, 8, 6}
    };

    for (const auto& c : cases) {
        assert(can_poc_timing_init(
            &timing, c.clock, c.bitrate));

        assert(timing.ticks_per_bit == c.ticks);
        assert(timing.sample_tick == c.sample);

        for (uint32_t i = 1; i <= c.ticks; i++) {
            can_poc_event_t event =
                can_poc_timing_step(&timing);

            if (i == c.sample)
                assert(event == CAN_POC_SAMPLE);
            else if (i == c.ticks)
                assert(event == CAN_POC_BIT_END);
            else
                assert(event == CAN_POC_NONE);
        }

        assert(timing.tick == 0);

        printf("Clock: %u | Bitrate: %u | Ticks: %u"
            " | Sample: %u | PASS\n",
            c.clock, c.bitrate, c.ticks, c.sample);
    }

    printf("All CAN timing tests passed.\n");

    return 0;
}