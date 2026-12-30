// Tests for joined pins, lights in a matrix, and the record of pin changes. Build:
// g++ -std=c++17 -I<folder that has picsim/> tests/jumper/test_joined.cc src/lib/jumper_{net,inputs,lit,trace}.cc
#include <stdio.h>
#include <string>
#include "../../src/lib/jumper_lit.h"
#include "../../src/lib/jumper_net.h"
#include "../../src/lib/jumper_trace.h"

static int failures = 0;
#define CHECK_EQUAL(got, want)                                                                          \
    if ((long long)(got) != (long long)(want)) {                                                        \
        printf("line %i: %s is %lli, not %lli\n", __LINE__, #got, (long long)(got), (long long)(want)); \
        failures++;                                                                                     \
    }

struct pin_t {
    char drive, pull;
    bool open_drain;
    int value;
};

static int level(std::initializer_list<pin_t> pins) {
    jumper_net_t net;
    for (const pin_t& pin : pins) {
        jumper_net_add(&net, pin.drive, pin.pull, pin.open_drain, pin.value);
    }
    return jumper_net_level(&net, 0);
}

int main() {
    const pin_t out_low = {'z', '-', false, 0}, out_high = {'z', '-', false, 1}, released = {'z', '-', true, 1};
    const pin_t pulled_up = {'z', 'u', false, 0}, pulled_down = {'z', 'd', false, 0};
    CHECK_EQUAL(level({out_low, pulled_up}), 0);  // a key in a row that is scanned
    CHECK_EQUAL(level({out_high, pulled_up}), 1);
    CHECK_EQUAL(level({out_high, pulled_down}), 1);
    CHECK_EQUAL(level({released, pulled_up}), 1);
    CHECK_EQUAL(level({released, pulled_down}), 0);
    CHECK_EQUAL(level({{'z', '-', true, 0}, pulled_up}), 0);
    CHECK_EQUAL(level({pulled_up, {'z', 'f', false, 0}}), 1);  // another row that is an input
    CHECK_EQUAL(level({out_low, out_high, pulled_up}), 0);
    CHECK_EQUAL(level({{'0', 'u', false, 0}, pulled_up}), 0);

    // Four digits take turns of 5 ms, and digit 2 shows only its first segment.
    picpin pins[8] = {};
    jumper_lit_t lit;
    jumper_lit_start(&lit, {1, 2, 3, 4}, {5, 6, 0});
    for (int us = 0; us < 90000; us++) {
        const int digit = us / 5000 % 4;
        for (int i = 0; i < 4; i++) {
            pins[i].value = i == digit;
        }
        pins[4].value = 1;
        pins[5].value = digit != 2;
        jumper_lit_step(&lit, pins, 1000);
    }
    CHECK_EQUAL(lit.mean[0], 50);
    CHECK_EQUAL(lit.mean[1], 50);
    CHECK_EQUAL(lit.mean[2 * 3 + 0], 50);
    CHECK_EQUAL(lit.mean[2 * 3 + 1], 0);
    CHECK_EQUAL(lit.mean[2 * 3 + 2], 50);

    jumper_trace_t trace;
    jumper_trace_start(&trace, {10, 11});
    jumper_trace_see(&trace, 10, 0, 1000);
    jumper_trace_see(&trace, 10, 0, 1100);  // nothing new
    jumper_trace_see(&trace, 12, 1, 1200);  // not wanted
    jumper_trace_see(&trace, 10, 1, 1256);
    jumper_trace_see(&trace, 11, 1, 1250);  // seen late
    jumper_trace_see(&trace, 10, 0, 1512);
    CHECK_EQUAL(jumper_trace_read(&trace, 3) == "base=1000 lost=0 0g100G0H", 1);
    CHECK_EQUAL(jumper_trace_read(&trace, 3) == "base=1512 lost=0 0g", 1);
    CHECK_EQUAL(jumper_trace_read(&trace, 3) == "base=1512 lost=0 ", 1);
    for (int i = 0; i < 40000; i++) {
        jumper_trace_see(&trace, 10, i % 2 == 0, 2000 + i);
    }
    CHECK_EQUAL(jumper_trace_read(&trace, 0).find("lost=7232 ") != std::string::npos, 1);

    if (!failures) {
        printf("test_joined: all passed\n");
    }
    return failures != 0;
}
