#include <cassert>
#include <cstdio>
#include <cstring>

#include "can_poc_frame.h"

void check_frame(const can_poc_frame_t* frame,
                 const char* expected) {

    can_poc_bits_t bits;

    assert(can_poc_encode_body(frame, &bits));
    assert(bits.count == strlen(expected));

    for (unsigned int i = 0; i < bits.count; i++) {
        assert(bits.bits[i] == (expected[i] == '1'));
    }

    printf("ID: 0x%03X | DLC: %u | Bits: %u | PASS\n",
           static_cast<unsigned>(frame->id),
           static_cast<unsigned>(frame->dlc),
           bits.count);
}

int main() {
    can_poc_frame_t frame1 = {0x123, 1, {0xA5}};

    check_frame(&frame1,
                "0"
                "00100100011"
                "000"
                "0001"
                "10100101");

    // Zero-byte frame
    can_poc_frame_t frame2 = {0x000, 0, {0}};

    check_frame(&frame2,
                "0"
                "00000000000"
                "000"
                "0000");

    // Maximum standard ID and eight data bytes
    can_poc_frame_t frame3 = {
        0x7FF, 8,
        {0x00, 0xFF, 0xA5, 0x5A,
         0x12, 0x34, 0x56, 0x78}
    };

    check_frame(&frame3,
                "0"
                "11111111111"
                "000"
                "1000"
                "00000000"
                "11111111"
                "10100101"
                "01011010"
                "00010010"
                "00110100"
                "01010110"
                "01111000");

    // Invalid frame parameters
    can_poc_bits_t bits;

    frame1.id = 0x800;
    assert(!can_poc_encode_body(&frame1, &bits));

    frame1.id = 0x123;
    frame1.dlc = 9;
    assert(!can_poc_encode_body(&frame1, &bits));

    printf("Invalid frame tests: PASS\n");
    printf("All CAN frame body tests passed.\n");

    return 0;
}