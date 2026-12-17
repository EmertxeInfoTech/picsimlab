#ifndef CAN_POC_TIMING_H
#define CAN_POC_TIMING_H

#include <cstdint>

struct can_poc_timing_t {
    uint32_t ticks_per_bit;
    uint32_t sample_tick;
    uint32_t tick;
};

enum can_poc_event_t {
    CAN_POC_NONE,
    CAN_POC_SAMPLE,
    CAN_POC_BIT_END
};

inline bool can_poc_timing_init(can_poc_timing_t* timing,
                               uint32_t clock,
                               uint32_t bitrate) {
    if (bitrate == 0 || clock % bitrate != 0)
        return false;

    uint32_t ticks = clock / bitrate;

    if (ticks < 8)
        return false;

    timing->ticks_per_bit = ticks;
    timing->sample_tick = (3ULL * ticks + 2) / 4;
    timing->tick = 0;

    return true;
}

inline can_poc_event_t can_poc_timing_step(
    can_poc_timing_t* timing) {

    timing->tick++;

    if (timing->tick == timing->sample_tick)
        return CAN_POC_SAMPLE;

    if (timing->tick == timing->ticks_per_bit) {
        timing->tick = 0;
        return CAN_POC_BIT_END;
    }

    return CAN_POC_NONE;
}

#endif