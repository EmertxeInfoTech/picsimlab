#ifndef CAN_POC_TIMER_H
#define CAN_POC_TIMER_H

#include <limits>

#include "can_poc_bus.h"
#include "can_poc_timing.h"
#include "can_poc_node.h"

template <class Board>
struct can_poc_timer_t {
    Board* pboard = nullptr;

    int timer_id = -1;
    uint32_t clock_hz = 0;

    can_poc_timing_t timing = {};
    can_poc_bus_t bus = {};
    can_poc_node_t nodes[2] = {};

    bool active = false;
    bool sample_phase = true;

    unsigned int callbacks = 0;
    unsigned int bits = 0;

    // Optional observer for virtual output pins.
    void (*observe)(void*, const can_poc_bus_t&) = nullptr;
    void* observer_arg = nullptr;

    can_poc_timer_t() = default;

    can_poc_timer_t(const can_poc_timer_t&) = delete;
    can_poc_timer_t& operator=(const can_poc_timer_t&) = delete;

    double delay_us(unsigned int ticks) const {

        // Prevent floating-point rounding from
        // truncating the reload to one tick too few.
        return (ticks + 0.25) * 1e6 / clock_hz;
    }

    static void timer_callback(void* arg) {
        auto* engine = static_cast<can_poc_timer_t*>(arg);
        engine->on_timer();
    }

    bool attach(Board* b, uint32_t bitrate) {

        if (!b || timer_id > 0)
            return false;

        double freq = b->MGetInstClockFreq();

        if (!(freq >= 1 &&
              freq <= std::numeric_limits<uint32_t>::max()))
            return false;

        clock_hz = static_cast<uint32_t>(freq);

        if (freq != clock_hz)
            return false;

        if (!can_poc_timing_init(
                &timing, clock_hz, bitrate))
            return false;

        pboard = b;

        can_poc_bus_init(&bus);
        can_poc_node_init(&nodes[0]);
        can_poc_node_init(&nodes[1]);

        timer_id = pboard->TimerRegister_us(
            delay_us(timing.sample_tick),
            timer_callback,
            this);

        if (timer_id <= 0) {
            pboard = nullptr;
            return false;
        }

        pboard->TimerSetState(timer_id, 0);

        return true;
    }

    void update_bus(bool a, bool b) {

        bool changed =
            bus.tx[0] != a || bus.tx[1] != b;

        can_poc_bus_drive(&bus, 0, a);
        can_poc_bus_drive(&bus, 1, b);
        can_poc_bus_resolve(&bus);

        if (changed && observe)
            observe(observer_arg, bus);
    }

    void drive_nodes() {

        update_bus(
            can_poc_node_drive(&nodes[0]),
            can_poc_node_drive(&nodes[1]));
    }

    // Start one or both nodes.
    bool start(const can_poc_frame_t* a,
               const can_poc_frame_t* b) {

        if (!pboard || timer_id <= 0 ||
            active || (!a && !b))
            return false;

        // This PoC assumes a fixed board clock.
        if (pboard->MGetInstClockFreq() != clock_hz)
            return false;

        can_poc_node_init(&nodes[0]);
        can_poc_node_init(&nodes[1]);

        if ((a && !can_poc_node_start(&nodes[0], a)) ||
            (b && !can_poc_node_start(&nodes[1], b))) {

            can_poc_node_init(&nodes[0]);
            can_poc_node_init(&nodes[1]);
            return false;
        }

        bits = 0;
        callbacks = 0;

        active = true;
        sample_phase = true;

        // Drive SOF immediately.
        drive_nodes();

        pboard->TimerChange_us(
            timer_id, delay_us(timing.sample_tick));

        pboard->TimerSetState(timer_id, 1);

        return true;
    }

    void on_timer() {

        if (!active)
            return;

        callbacks++;

        if (sample_phase) {

            bool level = can_poc_bus_sample(&bus);

            can_poc_node_sample(&nodes[0], level);
            can_poc_node_sample(&nodes[1], level);

            sample_phase = false;

            pboard->TimerChange_us(
                timer_id,
                delay_us(timing.ticks_per_bit -
                         timing.sample_tick));

        } else {

            can_poc_node_end_bit(&nodes[0]);
            can_poc_node_end_bit(&nodes[1]);

            bits++;

            if (!nodes[0].tx_active &&
                !nodes[1].tx_active) {

                active = false;

                pboard->TimerSetState(timer_id, 0);

                update_bus(1, 1);
                return;
            }

            // Start the next bit.
            drive_nodes();

            sample_phase = true;

            pboard->TimerChange_us(
                timer_id, delay_us(timing.sample_tick));
        }
    }

    // Call outside a timer callback.
    void detach() {

        if (pboard && timer_id > 0) {

            pboard->TimerSetState(timer_id, 0);
            pboard->TimerUnregister(timer_id);
        }

        active = false;

        update_bus(1, 1);

        timer_id = -1;
        pboard = nullptr;
    }
};

#endif