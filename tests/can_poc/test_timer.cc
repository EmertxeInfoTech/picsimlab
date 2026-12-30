#include <cassert>
#include <cstdio>

#include "can_poc_timer.h"

// Minimal reproduction of PICSimLab's timer behaviour.
struct mock_board_t {

    double frequency = 16000000;

    unsigned int reload = 0;
    unsigned int timer = 0;
    unsigned int ticks = 0;

    bool enabled = false;

    void (*callback)(void*) = nullptr;
    void* arg = nullptr;

    double MGetInstClockFreq() const {
        return frequency;
    }

    int TimerRegister_us(double micros,
                         void (*cb)(void*),
                         void* data) {

        if (callback)
            return -1;

        TimerChange_us(1, micros);

        callback = cb;
        arg = data;
        enabled = true;

        return 1;
    }

    int TimerChange_us(int id, double micros) {

        assert(id == 1);

        reload = micros * 1e-6 * frequency;

        if (reload == 0)
            reload = 1;

        timer = reload;

        return 0;
    }

    int TimerSetState(int id, int state) {

        assert(id == 1);

        enabled = state;

        if (enabled)
            timer = reload;

        return 0;
    }

    int TimerUnregister(int id) {

        assert(id == 1);

        enabled = false;
        callback = nullptr;

        return 0;
    }

    void tick() {

        ticks++;

        if (enabled) {

            timer--;

            if (timer == 0) {
                callback(arg);
                timer = reload;
            }
        }
    }
};

static void test_timer(const char* name,
                       uint32_t clock,
                       uint32_t bitrate,
                       uint32_t expected_sample_tick) {

    const uint32_t expected_bit_ticks =
        clock / bitrate;

    const uint32_t expected_tail_ticks =
        expected_bit_ticks - expected_sample_tick;

    mock_board_t board;
    board.frequency = clock;

    can_poc_timer_t<mock_board_t> engine;

    assert(engine.attach(&board, bitrate));
    assert(!board.enabled);

    // Verify exact timer reload after registration.
    assert(engine.timing.ticks_per_bit ==
           expected_bit_ticks);

    assert(engine.timing.sample_tick ==
           expected_sample_tick);

    assert(board.reload == expected_sample_tick);
    assert(board.timer == expected_sample_tick);

    can_poc_frame_t frame = {0x123, 1, {0xA5}};

    assert(engine.start(&frame, nullptr));

    assert(board.enabled);
    assert(board.reload == expected_sample_tick);

    unsigned int last_callback_tick = board.ticks;
    unsigned int expected_interval = expected_sample_tick;

    while (engine.active) {

        assert(board.ticks < 100000);

        unsigned int previous_callbacks =
            engine.callbacks;

        board.tick();

        if (engine.callbacks != previous_callbacks) {

            assert(engine.callbacks ==
                   previous_callbacks + 1);

            // Verify exact elapsed ticks between callbacks.
            assert(board.ticks - last_callback_tick ==
                   expected_interval);

            last_callback_tick = board.ticks;

            if (engine.active) {

                // Verify the next scheduled interval.
                expected_interval =
                    (engine.callbacks % 2 == 0)
                    ? expected_sample_tick
                    : expected_tail_ticks;

                // Check the actual integer reload.
                assert(board.reload == expected_interval);
                assert(board.timer == expected_interval);
            }
        }
    }

    // Check successful transmission.
    assert(engine.nodes[0].tx_done);
    assert(engine.nodes[0].tx_acked);
    assert(!engine.nodes[0].tx_error);

    // Check successful reception.
    assert(engine.nodes[1].rx.state ==
           CAN_POC_RX_COMPLETE);

    assert(engine.nodes[1].rx.frame.id == 0x123);
    assert(engine.nodes[1].rx.frame.dlc == 1);
    assert(engine.nodes[1].rx.frame.data[0] == 0xA5);

    // Check the total frame duration.
    assert(engine.bits == 57);
    assert(engine.callbacks == 114);

    assert(board.ticks ==
           57 * expected_bit_ticks);

    assert(!board.enabled);

    printf("%s | %u kbit/s | "
           "Sample: %u | Remaining: %u | "
           "%u ticks | %u callbacks | PASS\n",
           name,
           bitrate / 1000,
           expected_sample_tick,
           expected_tail_ticks,
           board.ticks,
           engine.callbacks);

    engine.detach();

    assert(board.callback == nullptr);
}

static void test_unsupported_pic16_bitrate() {

    mock_board_t board;
    board.frequency = 1000000;

    can_poc_timer_t<mock_board_t> engine;

    assert(!engine.attach(&board, 500000));

    assert(board.callback == nullptr);
    assert(!board.enabled);

    printf("PIC16 | 500 kbit/s | "
           "Rejected as expected | PASS\n");
}

int main() {

    test_timer("Uno", 16000000, 125000, 96);
    test_timer("Uno", 16000000, 500000, 24);

    test_timer("PIC18", 5000000, 125000, 30);
    test_timer("PIC18", 5000000, 500000, 8);

    test_timer("ESP32", 4000000, 125000, 24);
    test_timer("ESP32", 4000000, 500000, 6);

    test_timer("PIC16", 1000000, 125000, 6);

    test_unsupported_pic16_bitrate();

    printf("All CAN timer adapter tests passed.\n");

    return 0;
}