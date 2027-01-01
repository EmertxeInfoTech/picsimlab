// What a 24C32 and a 24C256 keep, and how they want to be written. Build:
// c++ -std=c++20 -I<folder that has picsim/> tests/jumper/test_memory.cc src/devices/{mi2c_24CXXX,bitbang_i2c}.cc (on a Mac with -Wl,-undefined,dynamic_lookup)
#include <stdio.h>
#include <vector>
#include "../../src/lib/board.h"
#include "../../src/devices/mi2c_24CXXX.h"

int ioupdated;  // of the board library
static mi2c_t mem;
static int failed;
static void check(const char* what, bool good) {
    if (!good) {
        printf("FAILED: %s\n", what);
        failed++;
    }
}
static int bus(int scl, int sda) { return mi2c_io(&mem, scl, sda); }
static void begin(void) { bus(1, 1), bus(1, 0), bus(0, 0); }
static void end(void) { bus(0, 0), bus(1, 0), bus(1, 1); }
static bool put(int byte) {
    for (int bit = 7; bit >= 0; bit--) {
        const int sda = (byte >> bit) & 1;
        bus(0, sda), bus(1, sda), bus(0, sda);
    }
    bus(0, 1);
    const bool heard = !bus(1, 1);
    bus(0, 1);
    return heard;
}
static int get(bool more) {
    int byte = 0;
    for (int bit = 0; bit < 8; bit++) {
        const int sda = bus(0, 1);
        bus(1, sda);
        byte = byte << 1 | sda;
        bus(0, sda);
    }
    bus(0, !more), bus(1, !more), bus(0, !more);
    return byte;
}
static void write(int address, std::vector<int> bytes) {
    begin(), put(0xA0), put(address >> 8), put(address & 255);
    for (int byte : bytes) put(byte);
    end();
}
static std::vector<int> read(int address, int count) {
    begin(), put(0xA0), put(address >> 8), put(address & 255), end();
    begin(), put(0xA1);
    std::vector<int> bytes;
    for (int i = 0; i < count; i++) bytes.push_back(get(i < count - 1));
    end();
    return bytes;
}
typedef std::vector<int> bytes;
static bool there(int address = 0xA0) {
    begin();
    const bool heard = put(address);
    end();
    return heard;
}

int main(void) {
    mi2c_init_null(&mem);
    mi2c_init(&mem, 32);
    check("a new one is full of 1s", read(0, 2) == bytes({0xFF, 0xFF}));
    write(0x0100, {1, 2, 3});
    check("without a write time it is ready at once", there() && read(0x0100, 4) == bytes({1, 2, 3, 0xFF}));
    write(0x0FFF, {7});
    check("after the last byte comes the first", (write(0, {8}), read(0x0FFF, 2)) == bytes({7, 8}));
    check("an address has only as many bits as it needs", read(0xFFFF, 1)[0] == 7);  // read outside the memory
    write(0x8100, {9});
    check("also for writing", read(0x0100, 1)[0] == 9);

    write(0x021E, {1, 2, 3, 4});
    check("a page ends, and then begins again", read(0x021E, 3) == bytes({1, 2, 0xFF}) && read(0x0200, 2) == bytes({3, 4}));
    begin(), put(0xA0), put(3), put(0), put(5);
    check("nothing is kept before the stop", mem.data[0x300] == 0xFF);
    begin(), put(0xA1), get(false), end();
    check("nor after a start instead of it", mem.data[0x300] == 0xFF);

    mem.slow = 1;
    write(0x0400, {6});
    check("it doesn't answer while it writes", mem.busy && !there());
    mi2c_written(&mem);
    check("and then it does", there() && read(0x0400, 1)[0] == 6);
    mi2c_set_addr(&mem, 0x52);
    check("another address", there(0xA4) && !there());
    write(0x0400, {1});
    check("writing to it is for somebody else", !mem.busy);
    mi2c_set_addr(&mem, 0x50);
    mem.protect = 1;
    write(0x0400, {1});
    check("WP keeps what is there, without a write time", !mem.busy && read(0x0400, 1)[0] == 6);
    mi2c_end(&mem);

    mi2c_init(&mem, 256);
    mem.slow = mem.protect = 0;
    write(0x7FFE, {1, 2, 3});
    check("a 24C256 has pages of 64", mem.data[0x7FFE] == 1 && mem.data[0x7FFF] == 2 && mem.data[0x7FC0] == 3);
    mi2c_end(&mem);

    // A 24C04 has the ninth bit of the address in its own.
    mi2c_init(&mem, 4);
    begin(), put(0xA2), put(0x0F), put(1), put(2), end();
    check("a 24C04", mem.data[0x10F] == 1 && mem.data[0x100] == 2);
    begin(), put(0xAE), put(0x20), put(3), end();
    check("and its two highest bits don't matter", mem.data[0x120] == 3);
    mi2c_end(&mem);
    if (!failed) puts("all passed");
    return failed != 0;
}
