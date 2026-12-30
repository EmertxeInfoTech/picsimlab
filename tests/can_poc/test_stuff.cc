#include <cassert>
#include <cstdio>

#include "can_poc_stuff.h"
#include "can_poc_crc.h"

static can_poc_bits_t make_bits(const char* text) {
    can_poc_bits_t bits = {};

    for (unsigned int i = 0; text[i] != '\0'; i++) {
        assert(text[i] == '0' || text[i] == '1');
        can_poc_append_bits(&bits, text[i] == '1', 1);
    }

    return bits;
}

static void check_equal(const can_poc_bits_t& a,
                        const can_poc_bits_t& b) {
    assert(a.count == b.count);

    for (unsigned int i = 0; i < a.count; i++) {
        assert(a.bits[i] == b.bits[i]);
    }
}

static void test_stuff(const char* input,
                       const char* expected) {
    can_poc_bits_t original = make_bits(input);
    can_poc_bits_t expected_bits = make_bits(expected);
    can_poc_bits_t stuffed = {};
    can_poc_bits_t recovered = {};

    assert(can_poc_stuff(&original, &stuffed));
    check_equal(stuffed, expected_bits);

    assert(can_poc_destuff(&stuffed, &recovered));
    check_equal(original, recovered);

    printf("%s -> %s | PASS\n", input, expected);
}

int main() {
    test_stuff("00000", "000001");
    test_stuff("11111", "111110");
    test_stuff("01010101", "01010101");
    test_stuff("000001111", "00000111110");

    can_poc_bits_t invalid = make_bits("000000");
    can_poc_bits_t recovered = {};

    assert(!can_poc_destuff(&invalid, &recovered));

    printf("Stuff error detection: PASS\n");

    invalid = make_bits("00000");

    assert(!can_poc_destuff(&invalid, &recovered));

    printf("Missing stuff bit detection: PASS\n");

    // Test a CAN frame body with its CRC sequence.
    can_poc_frame_t frame = {0x123, 1, {0xA5}};

    can_poc_bits_t raw = {};
    can_poc_bits_t stuffed = {};

    assert(can_poc_encode_body(&frame, &raw));

    uint16_t crc = can_poc_crc15(&raw);

    assert(crc == 0x040C);

    can_poc_append_bits(&raw, crc, 15);

    assert(can_poc_stuff(&raw, &stuffed));
    assert(raw.count == 42);
    assert(stuffed.count == 44);

    assert(can_poc_destuff(&stuffed, &recovered));

    check_equal(raw, recovered);

    assert(can_poc_crc15(&recovered) == 0);

    printf("Original frame bits: %u\n", raw.count);
    printf("Stuffed frame bits: %u\n", stuffed.count);
    printf("Frame recovery and CRC verification: PASS\n");

    printf("All CAN bit stuffing tests passed.\n");

    return 0;
}