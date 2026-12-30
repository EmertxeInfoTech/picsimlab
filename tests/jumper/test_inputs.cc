// Tests for what an input pin reads. Build: g++ -std=c++17 tests/jumper/test_inputs.cc src/lib/jumper_inputs.cc
#include <stdio.h>
#include <initializer_list>
#include "../../src/lib/jumper_inputs.h"

static int failures = 0;
#define CHECK_EQUAL(got, want)                                                                      \
    if ((long long)(got) != (long long)(want)) {                                                    \
        printf("line %i: %s is %lli, not %lli\n", __LINE__, #got, (long long)(got), (long long)(want)); \
        failures++;                                                                                 \
    }

int main() {
    for (char pull : {'u', 'd', 'f'}) {
        CHECK_EQUAL(jumper_input_level('1', pull, 0), 1);
        CHECK_EQUAL(jumper_input_level('0', pull, 0), 0);
    }
    for (char drive : {'z', 'f'}) {
        for (uint64_t ns = 0; ns < 1000000000; ns += 1000000) {
            CHECK_EQUAL(jumper_input_level(drive, 'u', ns), 1);
            CHECK_EQUAL(jumper_input_level(drive, 'd', ns), 0);
            CHECK_EQUAL(jumper_input_level(drive, 'a', ns), 0);
        }
    }
    int highs = 0, changes = 0, last = 0;
    for (uint64_t ns = 0; ns < 1000000000; ns += 100000) {
        CHECK_EQUAL(jumper_input_level('z', 'f', ns), 0);
        const int level = jumper_input_level('f', 'f', ns);
        highs += level;
        changes += level != last;
        last = level;
    }
    CHECK_EQUAL(highs > 3000 && highs < 7000, 1);
    CHECK_EQUAL(changes > 30 && changes < 500, 1);  // slow enough to be seen, as on a real board
    if (!failures) {
        printf("test_inputs: all passed\n");
    }
    return failures != 0;
}
