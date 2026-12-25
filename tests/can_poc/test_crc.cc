#include <cassert>
#include <cstdio>

#include "can_poc_crc.h"

int main() {
    // Test 1: Known CRC-15/CAN reference
    can_poc_bits_t bits = {};

    const char* reference = "123456789";

    for (unsigned int i = 0; i < 9; i++) {
        can_poc_append_bits(&bits, reference[i], 8);
    }

    assert(can_poc_crc15(&bits) == 0x059E);
    printf("CRC reference test: PASS\n");

    // Test 2: Calculate CRC for our CAN frame
    can_poc_frame_t frame = {0x123, 1, {0xA5}};

    assert(can_poc_encode_body(&frame, &bits));

    uint16_t crc = can_poc_crc15(&bits);

    assert(crc == 0x040C);

    printf("Frame CRC: 0x%04X | PASS\n",
           static_cast<unsigned>(crc));

    // Test 3: Append and verify CRC
    can_poc_append_bits(&bits, crc, 15);

    assert(bits.count == 42);
    assert(can_poc_crc15(&bits) == 0);

    printf("CRC verification: PASS\n");

    // Test 4: Introduce a single-bit error
    bits.bits[19] = !bits.bits[19];

    assert(can_poc_crc15(&bits) != 0);

    printf("Corrupted frame detection: PASS\n");

    printf("All CAN CRC tests passed.\n");

    return 0;
}