// Unit test for the sensors that answer.
//   c++ -std=c++17 -Wall -o /tmp/test_answer tests/jumper/test_answer.cc src/lib/jumper_answer.cc && /tmp/test_answer

#include <stdio.h>
#include "../../src/lib/jumper_answer.h"

static int failures = 0;

#define CHECK_EQUAL(actual, expected)                                                                      \
    do {                                                                                                   \
        long long a = (actual), e = (expected);                                                            \
        if (a != e) {                                                                                      \
            printf("%s:%i: %s is %lli, expected %lli\n", __FILE__, __LINE__, #actual, a, e);               \
            failures++;                                                                                    \
        }                                                                                                  \
    } while (0)

// Pin 1 asks with 10 us high, and pin 2 answers after 400 us, for 1 ms.
static jumper_answer_t sonar() {
    jumper_answer_t answer;
    answer.watch = 1;
    answer.pin = 2;
    answer.level = true;
    answer.least = 10000;
    answer.times = {400000, 1000000};
    return answer;
}

static void answers_with_a_pulse() {
    jumper_answer_t answer = sonar();
    CHECK_EQUAL(jumper_answer_see(&answer, 1, 0, 0), false);
    CHECK_EQUAL(jumper_answer_see(&answer, 1, 1, 50000), false);
    CHECK_EQUAL(jumper_answer_see(&answer, 3, 0, 60000), false);  // another pin
    CHECK_EQUAL(jumper_answer_see(&answer, 1, 0, 60000), true);
    CHECK_EQUAL(answer.due, 460000);
    CHECK_EQUAL(jumper_answer_step(&answer, 459999), false);
    CHECK_EQUAL(jumper_answer_step(&answer, 460000), true);
    CHECK_EQUAL(answer.now, 1);
    CHECK_EQUAL(answer.due, 1460000);
    CHECK_EQUAL(jumper_answer_step(&answer, 1460500), true);
    CHECK_EQUAL(answer.now, 0);
    CHECK_EQUAL(answer.due, 0);
    CHECK_EQUAL(jumper_answer_step(&answer, 9000000), false);
}

static void ignores_what_is_too_short_or_too_early() {
    jumper_answer_t answer = sonar();
    jumper_answer_see(&answer, 1, 0, 0);
    jumper_answer_see(&answer, 1, 1, 50000);
    CHECK_EQUAL(jumper_answer_see(&answer, 1, 0, 59999), false);
    jumper_answer_see(&answer, 1, 1, 70000);
    CHECK_EQUAL(jumper_answer_see(&answer, 1, 0, 90000), true);
    jumper_answer_see(&answer, 1, 1, 100000);
    CHECK_EQUAL(jumper_answer_see(&answer, 1, 0, 200000), false);  // it is still answering
    CHECK_EQUAL(answer.due, 490000);

    jumper_answer_t late = sonar();
    jumper_answer_see(&late, 1, 1, 50000);
    CHECK_EQUAL(jumper_answer_see(&late, 1, 0, 49000), false);  // seen in the wrong order
}

static void finishes_an_answer_with_the_old_times() {
    jumper_answer_t answer = sonar();
    jumper_answer_see(&answer, 1, 1, 0);
    jumper_answer_see(&answer, 1, 0, 20000);
    answer.times = {400000, 5000};
    jumper_answer_step(&answer, 420000);
    CHECK_EQUAL(answer.due, 1420000);
}

static void one_pin_can_ask_and_answer() {
    jumper_answer_t answer = sonar();
    answer.pin = 1;
    answer.level = false;
    answer.rest = true;
    answer.least = 18000000;
    answer.times = {30000, 80000, 80000, 50000};
    jumper_answer_see(&answer, 1, 1, 0);
    jumper_answer_see(&answer, 1, 0, 1000000);
    CHECK_EQUAL(jumper_answer_see(&answer, 1, 1, 20000000), true);
    uint64_t ns = 20000000;
    int changes = 0;
    while (answer.due) {
        ns = answer.due;
        jumper_answer_step(&answer, ns);
        CHECK_EQUAL(jumper_answer_see(&answer, 1, answer.now, ns), false);  // it sees its own answer
        changes++;
    }
    CHECK_EQUAL(changes, 4);
    CHECK_EQUAL(answer.now, 1);
    CHECK_EQUAL(ns, 20240000);
}

int main() {
    answers_with_a_pulse();
    ignores_what_is_too_short_or_too_early();
    finishes_an_answer_with_the_old_times();
    one_pin_can_ask_and_answer();
    printf(failures ? "%i failed\n" : "all passed\n", failures);
    return failures != 0;
}
