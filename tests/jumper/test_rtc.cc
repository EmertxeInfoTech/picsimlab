// What a DS1307 clock keeps, and what it says over I2C. Build:
// c++ -std=c++20 -I<folder that has picsim/> tests/jumper/test_rtc.cc src/devices/{rtc_ds1307,bitbang_i2c}.cc (on a Mac with -Wl,-undefined,dynamic_lookup)
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "../../src/lib/board.h"
#include "../../src/devices/rtc_ds1307.h"

int ioupdated;  // of the board library
static rtc_ds1307_t rtc;
static int failed;
static void check(const char* what, bool good) {
    if (!good) {
        printf("FAILED: %s\n", what);
        failed++;
    }
}
static int bus(int scl, int sda) { return rtc_ds1307_I2C_io(&rtc, scl, sda); }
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
    begin(), put(0xD0), put(address);
    for (int byte : bytes) put(byte);
    end();
}
static std::vector<int> read(int address, int count) {
    begin(), put(0xD0), put(address), end();
    begin(), put(0xD1);
    std::vector<int> bytes;
    for (int i = 0; i < count; i++) bytes.push_back(get(i < count - 1));
    end();
    return bytes;
}
static std::string time_now(void) {
    std::string text;
    char two[4];
    for (int byte : read(0, 7)) snprintf(two, sizeof two, "%02X ", byte), text += two;
    return text;
}
static void second(void) { rtc_ds1307_half_second(&rtc), rtc_ds1307_half_second(&rtc); }
static void becomes(const char* what, std::vector<int> from, const char* to) {
    write(0, from), second();
    const std::string now = time_now();
    if (now != to) printf("%s: %s instead of %s\n", what, now.c_str(), to);
    check(what, now == to);
}

int main(void) {
    rtc_ds1307_init(&rtc, NULL);
    begin(), check("it answers to 0x68", put(0xD0)), end();

    becomes("a second passes", {0x58, 0x59, 0x22, 0x05, 0x31, 0x12, 0x26}, "59 59 22 05 31 12 26 ");
    becomes("a new year", {0x59, 0x59, 0x23, 0x05, 0x31, 0x12, 0x26}, "00 00 00 06 01 01 27 ");
    becomes("the weekday is whatever the program calls it, and goes from 7 to 1", {0x59, 0x59, 0x23, 0x07, 0x01, 0x01, 0x27}, "00 00 00 01 02 01 27 ");
    becomes("no leap year", {0x59, 0x59, 0x23, 0x01, 0x28, 0x02, 0x27}, "00 00 00 02 01 03 27 ");
    becomes("a leap year", {0x59, 0x59, 0x23, 0x01, 0x28, 0x02, 0x28}, "00 00 00 02 29 02 28 ");
    becomes("after 99 comes 00", {0x59, 0x59, 0x23, 0x01, 0x31, 0x12, 0x99}, "00 00 00 02 01 01 00 ");
    becomes("noon, in 12 hours", {0x59, 0x59, 0x51, 0x01, 0x01, 0x01, 0x27}, "00 00 72 01 01 01 27 ");
    becomes("1 in the afternoon", {0x59, 0x59, 0x72, 0x01, 0x01, 0x01, 0x27}, "00 00 61 01 01 01 27 ");
    becomes("midnight, in 12 hours", {0x59, 0x59, 0x71, 0x01, 0x01, 0x01, 0x27}, "00 00 52 02 02 01 27 ");
    becomes("it stands still while CH is 1", {0x80 | 0x30, 0, 0, 1, 1, 1, 0}, "B0 00 00 01 01 01 00 ");

    write(0, {0x10, 0, 0, 1, 1, 1, 0});
    rtc_ds1307_half_second(&rtc), write(0, {0x10}), rtc_ds1307_half_second(&rtc);
    check("writing the seconds begins a whole second", read(0, 1)[0] == 0x10);

    write(0, {0x59, 0x59, 0x23, 0x01, 0x31, 0x12, 0x26});
    begin(), put(0xD0), put(0), end(), begin(), put(0xD1);
    const int seconds = get(true);
    second();
    const int minutes = get(false);
    end();
    check("what is read together belongs together", seconds == 0x59 && minutes == 0x59);

    write(0x08, {1, 2, 3});
    check("its memory", read(0x08, 3) == (std::vector<int>{1, 2, 3}));
    write(0x3F, {0xAB, 0x25});
    check("after the last register comes the first", read(0x3F, 2) == (std::vector<int>{0xAB, 0x25}));
    write(0xC8, {0x77});  // wrote outside the memory
    check("an address has 6 bits", read(0x08, 1)[0] == 0x77);

    write(7, {0x80}), check("OUT lets go of SQ", rtc.sq == 1);
    write(7, {0x00}), check("OUT pulls SQ down", rtc.sq == 0);
    write(7, {0x10}), write(0, {0});
    check("SQ goes down as a second begins", rtc.sq == 0);
    rtc_ds1307_half_second(&rtc), check("and up in its middle", rtc.sq == 1);
    rtc_ds1307_half_second(&rtc), check("and down again", rtc.sq == 0 && read(0, 1)[0] == 1);
    rtc_ds1307_rst(&rtc), check("a reset of the board changes nothing in it", read(0, 1)[0] == 1);

    write(0, {0x01, 0x00, 0x00, 0x02, 0x01, 0x01, 0x27});
    unsigned char kept[64];
    memcpy(kept, rtc.data, 64);
    write(0, {0x80, 0, 0, 1, 1, 1, 0}), write(8, {0});
    rtc_ds1307_restore(&rtc, kept, 3600 + 5);
    check("its battery kept the time", time_now() == "06 00 01 02 01 01 27 ");
    check("and the memory", read(8, 1)[0] == 0x77);
    kept[0] = 0x80;
    rtc_ds1307_restore(&rtc, kept, 100);
    check("a clock that stood still still does", read(0, 1)[0] == 0x80);
    if (!failed) puts("all passed");
    return failed != 0;
}
