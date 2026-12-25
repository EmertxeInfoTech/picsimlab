#include <cassert>
#include <cstdio>
#include <cstdint>

#include "can_poc_timer.h"

// Mock PICSimLab board timer behaviour.
struct MockBoard {

    uint32_t clock_hz;

    uint32_t reload = 0;
    uint32_t remaining = 0;

    uint64_t elapsed_ticks = 0;

    bool registered = false;
    bool enabled = false;

    void (*callback)(void*) = nullptr;
    void* callback_arg = nullptr;

    explicit MockBoard(uint32_t clock)
        : clock_hz(clock) {}

    double MGetInstClockFreq() const {
        return clock_hz;
    }

    int TimerRegister_us(
        double micros,
        void (*cb)(void*),
        void* arg) {

        assert(!registered);

        registered = true;

        callback = cb;
        callback_arg = arg;

        TimerChange_us(1, micros);

        enabled = true;

        return 1;
    }

    int TimerChange_us(int id, double micros) {

        assert(id == 1);
        assert(registered);

        reload = static_cast<uint32_t>(
            micros * 1e-6 * clock_hz);

        if (reload == 0)
            reload = 1;

        remaining = reload;

        return 0;
    }

    int TimerSetState(int id, int state) {

        assert(id == 1);
        assert(registered);

        enabled = state != 0;

        if (enabled)
            remaining = reload;

        return 0;
    }

    int TimerUnregister(int id) {

        assert(id == 1);
        assert(registered);

        enabled = false;
        registered = false;

        callback = nullptr;
        callback_arg = nullptr;

        return 0;
    }

    // Simulate individual board instruction ticks.
    void advance(uint32_t ticks) {

        for (uint32_t i = 0; i < ticks; i++) {

            elapsed_ticks++;

            if (enabled) {

                remaining--;

                if (remaining == 0) {

                    callback(callback_arg);

                    remaining = reload;
                }
            }
        }
    }
};

void test_periodic(
    const char* board_name,
    uint32_t clock_hz,
    uint32_t bitrate) {

    MockBoard board(clock_hz);

    can_poc_timer_t<MockBoard> engine;

    assert(engine.attach(&board, bitrate));

    assert(engine.start_periodic());

    // Starting periodic traffic twice must fail.
    assert(!engine.start_periodic());

    const uint32_t period_ticks =
        clock_hz / 1000;

    const uint32_t ticks_per_bit =
        clock_hz / bitrate;

    const unsigned int frame_count = 100;

    for (unsigned int i = 0; i < frame_count; i++) {

        unsigned int sender = i % 2;

        // Previously verified wire-frame lengths.
        unsigned int expected_bits =
            sender == 0 ? 57 : 56;

        uint32_t frame_ticks =
            expected_bits * ticks_per_bit;

        // Verify exact frame start time.
        assert(board.elapsed_ticks ==
               static_cast<uint64_t>(i) * period_ticks);

        assert(engine.periodic_started == i + 1);
        assert(engine.periodic_completed == i);

        assert(engine.active);
        assert(engine.periodic);

        assert(engine.nodes[sender].tx_active);
        assert(!engine.nodes[1 - sender].tx_active);

        assert(engine.bus.level == 0);

        // The frame must still be active one tick
        // before its expected completion.
        board.advance(frame_ticks - 1);

        assert(engine.active);
        assert(engine.periodic_completed == i);

        // Complete the final bit.
        board.advance(1);

        assert(!engine.active);

        assert(engine.bits == expected_bits);
        assert(engine.callbacks == expected_bits * 2);

        assert(engine.periodic_completed == i + 1);
        assert(engine.periodic_acked == i + 1);
        assert(engine.periodic_errors == 0);

        assert(engine.bus.level == 1);

        // Wait for the remaining idle interval.
        uint32_t idle_ticks =
            period_ticks - frame_ticks;

        assert(idle_ticks > 0);

        board.advance(idle_ticks - 1);

        // The next frame must not start early.
        assert(!engine.active);
        assert(engine.periodic_started == i + 1);

        // Exactly one millisecond after frame start.
        board.advance(1);

        assert(engine.active);
        assert(engine.periodic_started == i + 2);
    }

    assert(engine.periodic_completed == frame_count);
    assert(engine.periodic_acked == frame_count);
    assert(engine.periodic_errors == 0);

    printf(
        "%s | %u kbit/s | "
        "100 frames | 1 ms interval | "
        "100 ACKs | 0 errors | PASS\n",
        board_name,
        static_cast<unsigned int>(bitrate / 1000));

    // Stop periodic traffic during the next frame.
    engine.detach();

    assert(!engine.active);
    assert(!engine.periodic);
    assert(!board.registered);
    assert(!board.enabled);
    assert(engine.bus.level == 1);

    uint64_t started = engine.periodic_started;

    board.advance(period_ticks * 2);

    // No further transmissions after detach.
    assert(engine.periodic_started == started);

    // Repeated detach must be safe.
    engine.detach();
}

int main() {

    test_periodic("Uno", 16000000, 125000);
    test_periodic("Uno", 16000000, 500000);

    test_periodic("PIC18", 5000000, 125000);
    test_periodic("PIC18", 5000000, 500000);

    test_periodic("ESP32", 4000000, 125000);
    test_periodic("ESP32", 4000000, 500000);

    printf("All CAN periodic transmission tests passed.\n");

    return 0;
}