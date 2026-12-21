#ifndef CAN_POC_TIMER_H
#define CAN_POC_TIMER_H

#include <cstdint>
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

    // Periodic transmission configuration.
    bool periodic = false;

    uint32_t period_ticks = 0;

    unsigned int periodic_sender = 0;

    uint64_t periodic_started = 0;
    uint64_t periodic_completed = 0;
    uint64_t periodic_acked = 0;
    uint64_t periodic_errors = 0;

    // Optional observer for virtual output pins.
    void (*observe)(void*, const can_poc_bus_t&) = nullptr;
    void* observer_arg = nullptr;

    can_poc_timer_t() = default;

    can_poc_timer_t(const can_poc_timer_t&) = delete;

    can_poc_timer_t& operator=(const can_poc_timer_t&) = delete;

    double delay_us(unsigned int ticks) const {

        // TimerChange_us computes an integer uint32_t Reload
        // from microseconds and the instruction clock frequency.
        // Adding 0.25 keeps the value inside the intended integer
        // tick interval, avoiding floating-point truncation to
        // one tick too few.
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
            timer_id,
            delay_us(timing.sample_tick));

        pboard->TimerSetState(timer_id, 1);

        return true;
    }

    // Start the next periodic frame.
    bool start_periodic_frame() {

        if (!periodic || !pboard ||
            timer_id <= 0 || active)
            return false;

        can_poc_frame_t frame_a = {
            0x123, 1, {0xA5}
        };

        can_poc_frame_t frame_b = {
            0x321, 1, {0x5A}
        };

        bool started;

        if (periodic_sender == 0)
            started = start(&frame_a, nullptr);
        else
            started = start(nullptr, &frame_b);

        if (!started) {

            periodic_errors++;
            periodic = false;

            pboard->TimerSetState(timer_id, 0);

            return false;
        }

        periodic_started++;

        return true;
    }

    // Start one frame per simulated millisecond.
    bool start_periodic() {

        if (!pboard || timer_id <= 0 ||
            active || periodic)
            return false;

        if (clock_hz % 1000 != 0)
            return false;

        period_ticks = clock_hz / 1000;

        periodic_sender = 0;

        periodic_started = 0;
        periodic_completed = 0;
        periodic_acked = 0;
        periodic_errors = 0;

        periodic = true;

        return start_periodic_frame();
    }

    void on_timer() {

        if (!active) {

            // The idle interval has ended.
            if (periodic)
                start_periodic_frame();

            return;
        }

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

                update_bus(1, 1);

                if (periodic) {

                    const auto& tx =
                        nodes[periodic_sender];

                    const auto& rx =
                        nodes[1 - periodic_sender].rx;

                    uint16_t expected_id =
                        periodic_sender == 0 ?
                        0x123 : 0x321;

                    uint8_t expected_data =
                        periodic_sender == 0 ?
                        0xA5 : 0x5A;

                    bool passed =
                        tx.tx_done &&
                        tx.tx_acked &&
                        !tx.tx_error &&
                        !tx.tx_lost_arbitration &&
                        rx.state == CAN_POC_RX_COMPLETE &&
                        rx.frame.id == expected_id &&
                        rx.frame.dlc == 1 &&
                        rx.frame.data[0] == expected_data;

                    periodic_completed++;

                    if (passed)
                        periodic_acked++;
                    else
                        periodic_errors++;

                    uint64_t used_ticks =
                        static_cast<uint64_t>(bits) *
                        timing.ticks_per_bit;

                    if (passed &&
                        used_ticks < period_ticks) {

                        unsigned int idle_ticks =
                            period_ticks - used_ticks;

                        // Alternate the transmitting node.
                        periodic_sender =
                            1 - periodic_sender;

                        // Wait until the next 1 ms boundary.
                        pboard->TimerChange_us(
                            timer_id,
                            delay_us(idle_ticks));

                        return;
                    }

                    // Stop periodic traffic on failure
                    // or scheduling overrun.
                    if (passed)
                        periodic_errors++;

                    periodic = false;
                }

                pboard->TimerSetState(timer_id, 0);

                return;
            }

            // Start the next bit.
            drive_nodes();

            sample_phase = true;

            pboard->TimerChange_us(
                timer_id,
                delay_us(timing.sample_tick));
        }
    }

    // Call outside a timer callback.
    void detach() {

        if (pboard && timer_id > 0) {

            pboard->TimerSetState(timer_id, 0);
            pboard->TimerUnregister(timer_id);
        }

        active = false;
        periodic = false;

        update_bus(1, 1);

        timer_id = -1;
        pboard = nullptr;
    }
};

#endif