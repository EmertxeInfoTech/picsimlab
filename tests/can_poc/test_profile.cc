#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdint>

#include "can_poc_timer.h"

// Reproduce the instruction-clock reload and callback behavior of board.
struct profile_mock_board_t {
    double frequency = 16000000;
    unsigned int reload = 0;
    uint64_t ticks = 0;
    bool enabled = false;
    void (*callback)(void*) = nullptr;
    void* arg = nullptr;

    double MGetInstClockFreq() const {
        return frequency;
    }

    int TimerRegister_us(double micros, void (*cb)(void*), void* data) {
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
        reload = static_cast<unsigned int>(micros * 1e-6 * frequency);
        if (reload == 0)
            reload = 1;
        return 0;
    }

    int TimerSetState(int id, int state) {
        assert(id == 1);
        enabled = state;
        return 0;
    }

    int TimerUnregister(int id) {
        assert(id == 1);
        enabled = false;
        callback = nullptr;
        return 0;
    }

    // Jump directly to the next timer callback's scheduled tick.
    void next_callback() {
        assert(enabled && callback && reload > 0);
        ticks += reload;
        callback(arg);
    }
};

static void test_profile(const char* name, uint32_t clock, uint32_t bitrate) {
    profile_mock_board_t board;
    board.frequency = clock;
    can_poc_timer_t<profile_mock_board_t> engine;
    assert(engine.attach(&board, bitrate));

    // A one-shot frame must not accumulate continuous-mode profiling.
    can_poc_frame_t frame = {0x123, 1, {0xA5}};
    assert(engine.start(&frame, nullptr));
    unsigned int one_shot_callbacks = 0;
    while (engine.active) {
        ++one_shot_callbacks;
        assert(one_shot_callbacks <= 114);
        board.next_callback();
    }

    assert(engine.nodes[0].tx_acked);
    assert(engine.bits == 57);
    assert(engine.callbacks == 114);
    assert(engine.profile_callbacks == 0);

    // Alternate 100 frames: A uses 57 bits, B uses 56 bits.
    const uint64_t start_ticks = board.ticks;
    assert(engine.start_periodic());
    const unsigned int frames = 100;

    while (engine.periodic_completed < frames) {
        assert(engine.periodic && board.enabled);
        assert(engine.profile_callbacks < 12000);
        board.next_callback();
    }

    const uint64_t expected_callbacks = 50 * 114 + 50 * 112 + 99;
    const uint64_t expected_ticks =
        99 * (clock / 1000) + 56 * (clock / bitrate);

    assert(engine.periodic_completed == frames);
    assert(engine.periodic_acked == frames);
    assert(engine.periodic_errors == 0);
    assert(engine.profile_callbacks == expected_callbacks);
    assert(engine.profile_sim_ticks == expected_ticks);
    assert(engine.profile_sim_ticks == board.ticks - start_ticks);

    const double expected_seconds = static_cast<double>(expected_ticks) / clock;
    assert(std::fabs(engine.profile_sim_seconds() - expected_seconds) < 1e-12);

    const unsigned int stride = engine.profile_every;
    if (stride != 0) {
        assert(engine.profile_samples == 1 + (expected_callbacks - 1) / (stride ? stride : 1u));
        assert(engine.profile_elapsed_us() >= 0);
        assert(std::isfinite(engine.profile_us_per_sim_second()));
    } else {
        assert(engine.profile_samples == 0);
        assert(std::isnan(engine.profile_us_per_sim_second()));
    }

    printf("%s | %u kbit/s | %llu callbacks | %llu ticks | "
           "%llu timed | PASS\n",
           name, bitrate / 1000,
           static_cast<unsigned long long>(engine.profile_callbacks),
           static_cast<unsigned long long>(engine.profile_sim_ticks),
           static_cast<unsigned long long>(engine.profile_samples));

    // Changing mode/bitrate detaches the timer. The next periodic session
    // must start with fresh counters, not accumulate the previous session.
    engine.detach();
    assert(engine.attach(&board, bitrate));
    assert(engine.start_periodic());
    assert(engine.profile_callbacks == 0);
    assert(engine.profile_samples == 0);
    assert(engine.profile_sim_ticks == 0);
    assert(engine.profile_elapsed_us() == 0);
    board.next_callback();
    assert(engine.profile_callbacks == 1);
    assert(engine.profile_sim_ticks == engine.timing.sample_tick);
    assert(engine.profile_samples == (stride ? 1u : 0u));
    engine.detach();
}

int main() {
    test_profile("Uno", 16000000, 125000);
    test_profile("Uno", 16000000, 500000);
    test_profile("PIC18", 5000000, 125000);
    test_profile("PIC18", 5000000, 500000);
    test_profile("ESP32", 4000000, 125000);
    test_profile("ESP32", 4000000, 500000);

    printf("All CAN profiling counter tests passed.\n");
    return 0;
}
