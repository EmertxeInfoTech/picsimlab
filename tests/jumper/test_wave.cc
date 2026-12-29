// Unit tests for the parts of Jumper's engine commands that need no emulator.
//   g++ -std=c++17 -Wall -o /tmp/test_wave tests/jumper/test_wave.cc src/lib/jumper_wave.cc && /tmp/test_wave

#include <stdio.h>
#include "../../src/lib/jumper_wave.h"

static int failures = 0;

#define CHECK_EQUAL(actual, expected)                                                                      \
    do {                                                                                                   \
        long long a = (actual), e = (expected);                                                            \
        if (a != e) {                                                                                      \
            printf("%s:%i: %s is %lli, expected %lli\n", __FILE__, __LINE__, #actual, a, e);               \
            failures++;                                                                                    \
        }                                                                                                  \
    } while (0)

static void measures_a_servo_signal() {
    jumper_wave_t wave = {};
    for (int us = 0; us < 100000; us++) {
        jumper_wave_step(&wave, us % 20000 < 1500, 1000);
    }
    CHECK_EQUAL(wave.period, 20000000);
    CHECK_EQUAL(wave.high, 1500000);
    CHECK_EQUAL(wave.edges, 9);  // the first level seen isn't an edge
}

static void follows_a_change_in_pulse_length() {
    jumper_wave_t wave = {};
    for (int us = 0; us < 100000; us++) {
        jumper_wave_step(&wave, us % 20000 < (us < 50000 ? 1000 : 2000), 1000);
    }
    CHECK_EQUAL(wave.high, 2000000);
}

static void reports_no_edges_on_a_steady_pin() {
    for (int level = 0; level < 2; level++) {
        jumper_wave_t wave = {};
        for (int us = 0; us < 1000; us++) {
            jumper_wave_step(&wave, level, 1000);
        }
        CHECK_EQUAL(wave.edges, 0);
        CHECK_EQUAL(wave.period, 0);
        CHECK_EQUAL(wave.high, 0);
    }
}

static void reports_nothing_partial() {
    // Watching starts in the middle of a pulse, so its length isn't known.
    jumper_wave_t wave = {};
    for (int us = 0; us < 100; us++) {
        jumper_wave_step(&wave, us < 50, 1000);
    }
    CHECK_EQUAL(wave.edges, 1);
    CHECK_EQUAL(wave.high, 0);
    CHECK_EQUAL(wave.period, 0);
}

static void reads_pull_settings() {
    CHECK_EQUAL(jumper_pull(0x8, 1), 'u');
    CHECK_EQUAL(jumper_pull(0x8, 0), 'd');
    CHECK_EQUAL(jumper_pull(0x4, 0), 'f');
    CHECK_EQUAL(jumper_pull(0x0, 0), 'a');
    CHECK_EQUAL(jumper_pull(0x3, 0), '-');
    CHECK_EQUAL(jumper_pull(0xB, 1), '-');
}

int main() {
    measures_a_servo_signal();
    follows_a_change_in_pulse_length();
    reports_no_edges_on_a_steady_pin();
    reports_nothing_partial();
    reads_pull_settings();
    printf(failures ? "%i checks failed\n" : "all passed\n", failures);
    return failures != 0;
}
