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
                       uint32_t bitrate) {

    mock_board_t board;
    board.frequency = clock;

    can_poc_timer_t<mock_board_t> engine;

    assert(engine.attach(&board, bitrate));
    assert(!board.enabled);

    can_poc_frame_t frame = {0x123, 1, {0xA5}};

    assert(engine.start(&frame, nullptr));

    while (engine.active) {

        assert(board.ticks < 100000);
        board.tick();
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

    // Check timing and callback count.
    assert(engine.bits == 57);
    assert(engine.callbacks == 114);

    assert(board.ticks ==
           57 * (clock / bitrate));

    assert(!board.enabled);

    printf("%s | %u kbit/s | %u ticks | "
           "%u callbacks | PASS\n",
           name,
           bitrate / 1000,
           board.ticks,
           engine.callbacks);

    engine.detach();

    assert(board.callback == nullptr);
}

int main() {

    test_timer("Uno", 16000000, 125000);
    test_timer("Uno", 16000000, 500000);

    test_timer("PIC18", 5000000, 125000);
    test_timer("PIC18", 5000000, 500000);

    test_timer("ESP32", 4000000, 125000);
    test_timer("ESP32", 4000000, 500000);

    printf("All CAN timer adapter tests passed.\n");

    return 0;
}