// What an SSD1306 shows after the messages that common libraries send. Build:
// g++ -std=c++17 -I<folder that has picsim/> tests/jumper/test_oled.cc src/devices/{lcd_ssd1306,bitbang_i2c,bitbang_spi}.cc (on a Mac with -Wl,-undefined,dynamic_lookup)
#include <stdio.h>
#include <string.h>
#include <vector>
#include "../../src/devices/lcd_ssd1306.h"

int ioupdated;  // of the board library
static lcd_ssd1306_t oled;
static int failed;
typedef std::vector<int> bytes;

static int bus(int scl, int sda) { return lcd_ssd1306_I2C_io(&oled, sda, scl); }

// One message, as on the wires. Returns whether every byte got its answer.
static bool send(const bytes& message, int address = 0x3C) {
    bytes all = {address << 1};
    all.insert(all.end(), message.begin(), message.end());
    bool heard = true;
    bus(1, 1), bus(1, 0), bus(0, 0);
    for (int byte : all) {
        for (int bit = 7; bit >= 0; bit--) {
            const int sda = (byte >> bit) & 1;
            bus(0, sda), bus(1, sda), bus(0, sda);
        }
        bus(0, 1);
        heard = !bus(1, 1) && heard;
        bus(0, 1);
    }
    bus(0, 0), bus(1, 0), bus(1, 1);
    return heard;
}
static void check(const char* what, bool good) {
    if (!good) {
        printf("FAILED: %s\n", what);
        failed++;
    }
}
static unsigned char shown[1024];
static int page(int x, int y) { return lcd_ssd1306_dots(&oled, shown), shown[y * 128 + x]; }

static void start(void) {
    lcd_ssd1306_init(&oled);
    // Adafruit's library
    send({0x00, 0xAE, 0xD5, 0x80, 0xA8, 63, 0xD3, 0, 0x40, 0x8D, 0x14, 0x20, 0x00, 0xA1, 0xC8});
    send({0x00, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0x2E, 0xAF});
}

int main(void) {
    start();
    check("it answers at its address", send({0x00, 0xE3}));
    check("and at no other", !send({0x00, 0xE3}, 0x3D));
    check("it is on, at the brightness of the program", oled.on && oled.contrast == 0xCF);

    send({0x00, 0x22, 0, 0xFF, 0x21, 0});
    send({0x00, 127});  // the last argument in a message of its own
    bytes picture = {0x40};
    for (int i = 0; i < 1024; i++) picture.push_back((i * 7 + i / 128) & 0xFF);
    check("a whole picture in one message is answered", send(picture));
    lcd_ssd1306_dots(&oled, shown);
    int wrong = 0;
    for (int i = 0; i < 1024; i++) wrong += shown[i] != picture[i + 1];
    check("and shown", wrong == 0);
    check("and leaves the place at the beginning", oled.x == 0 && oled.y == 0);

    // Page addressing, with a control byte before every command (0x80), as U8g2 and small examples do
    start();
    send({0x80, 0x20, 0x80, 0x02, 0x80, 0xB3, 0x80, 0x05, 0x80, 0x11, 0x40, 0xAA, 0x55});
    check("a control byte before every byte", page(0x15, 3) == 0xAA && page(0x16, 3) == 0x55);
    send({0x80, 0x81, 0x80, 0x10, 0x80, 0xA7});
    check("also before an argument", oled.contrast == 0x10 && page(0x15, 3) == 0x55);
    send({0x00, 0xA6, 0xA5});
    check("all on", page(0, 0) == 0xFF && page(127, 7) == 0xFF);
    send({0x00, 0xA4});
    check("and as before", page(0x15, 3) == 0xAA && page(0, 0) == 0);

    // Places outside don't harm anything
    send({0x00, 0xB7, 0x0F, 0x1F});
    send({0x40, 1, 2, 3});
    check("a column outside stays inside", oled.x < 128);

    // Which way up. A module has A1 and C8 for the pins at the top.
    // Scrolling, as Adafruit's library asks for it. A frame takes 10 ms, and the fastest setting here moves every 5.
    const uint64_t ms = 1000000;
    start();
    send({0x40, 0xAA, 0x55});
    send({0x00, 0x26, 0x00, 0, 0x00, 7, 0x00, 0xFF, 0x2F});
    lcd_ssd1306_scroll(&oled, 100 * ms);
    lcd_ssd1306_scroll(&oled, 251 * ms);
    check("it scrolls to the right", page(0, 0) == 0 && page(3, 0) == 0xAA && page(4, 0) == 0x55);
    lcd_ssd1306_scroll(&oled, 100 * ms + 128 * 50 * ms);
    check("and comes round", page(0, 0) == 0xAA && page(1, 0) == 0x55);
    send({0x00, 0x2E, 0x27, 0x00, 1, 0x07, 7, 0x00, 0xFF, 0x2F});
    lcd_ssd1306_scroll(&oled, 10000 * ms);
    lcd_ssd1306_scroll(&oled, 10100 * ms);
    check("only the chosen rows scroll", page(0, 0) == 0xAA);
    send({0x00, 0x2E, 0xA3, 0, 64, 0x2A, 0x00, 0, 0x00, 7, 1, 0x2F});
    lcd_ssd1306_scroll(&oled, 20000 * ms);
    lcd_ssd1306_scroll(&oled, 20100 * ms);
    check("to the left and up at once", page(126, 0) == 0x2A && page(127, 0) == 0x15 && page(126, 7) == 0x80);
    send({0x00, 0x2E});
    lcd_ssd1306_scroll(&oled, 30000 * ms);
    check("and it stops", page(126, 0) == 0xAA);

    start();
    send({0x40, 0x01});
    check("the first dot is at the top left", page(0, 0) == 0x01);
    send({0x00, 0xC0});
    check("C0 turns it upside down at once", page(0, 7) == 0x80);
    send({0x00, 0xC8, 0x48});
    check("the start line moves it", page(0, 0) == 0 && page(0, 7) == 0x01);
    lcd_ssd1306_init(&oled);
    send({0x00, 0x20, 0x00, 0xC8, 0xAF});
    send({0x40, 0x01});
    check("without A1 it is the other way round", page(127, 0) == 0x01);
    send({0x00, 0xAE});
    check("off", !oled.on);
    printf(failed ? "test_oled: %i FAILED\n" : "test_oled: all passed\n", failed);
    return failed != 0;
}
