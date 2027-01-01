// What an MPU6050 measures while it is held in some way, and turned. Build:
// g++ -std=c++17 -I<folder that has picsim/> tests/jumper/test_mpu.cc src/devices/{sen_mpu6050,bitbang_i2c}.cc (on a Mac with -Wl,-undefined,dynamic_lookup)
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <vector>
#include "../../src/devices/sen_mpu6050.h"

int ioupdated;  // of the board library
static mpu6050_t mpu;
static uint64_t now = 0;  // ns
static uint64_t clock_ns(void) { return now; }
static int failed;
static void check(const char* what, bool good) {
    if (!good) {
        printf("FAILED: %s\n", what);
        failed++;
    }
}

static int bus(int scl, int sda) { return mpu6050_io_I2C(&mpu, scl, sda); }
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
static void write(int address, int value) { begin(), put(0xD0), put(address), put(value), end(); }
static std::vector<int> read(int address, int count) {
    begin(), put(0xD0), put(address), end();
    begin(), put(0xD1);
    std::vector<int> bytes;
    for (int i = 0; i < count; i++) bytes.push_back(get(i < count - 1));
    end();
    return bytes;
}
struct sample { double a[3], degrees, w[3]; };
static sample measure(double g = 16384, double dps = 131) {
    const std::vector<int> b = read(0x3B, 14);
    double v[7];
    for (int i = 0; i < 7; i++) v[i] = (short)(b[2 * i] << 8 | b[2 * i + 1]);
    return {{v[0] / g, v[1] / g, v[2] / g}, v[3] / 340 + 36.53, {v[4] / dps, v[5] / dps, v[6] / dps}};
}
static bool near(double a, double b, double by = 0.002) { return fabs(a - b) < by; }
static void hold(double x, double y, double z) {
    const double degrees[3] = {x, y, z};
    mpu6050_hold(&mpu, degrees, clock_ns);
}
static const uint64_t ms = 1000000;

int main(void) {
    mpu6050_init(&mpu);
    hold(0, 0, 0);
    check("it says who it is", read(0x75, 1)[0] == 0x68);
    sample s = measure();
    check("asleep it measures nothing", s.a[2] == 0 && s.w[0] == 0);
    write(0x6B, 0);
    s = measure();
    check("flat: 1 g upwards, and still", near(s.a[0], 0) && near(s.a[1], 0) && near(s.a[2], 1) && s.w[0] == 0 && near(s.degrees, 25, 0.1));

    // Turned while the program measures every 5 ms. What the gyroscope says adds up to the angle.
    hold(30, 0, 0);
    double sum = 0, most = 0;
    for (int i = 0; i < 600; i++) {
        now += 5 * ms;
        s = measure();
        sum += s.w[0] * 0.005;
        most = fmax(most, s.w[0]);
    }
    check("the gyroscope adds up to 30 degrees", near(sum, 30, 0.6));
    check("it turns as a hand does, in the smallest range", most > 40 && most < 250);
    check("then it is still, and tipped", s.w[0] == 0 && near(s.a[1], 0.5) && near(s.a[2], sqrt(0.75)));
    check("the angle can be worked out", near(atan2(s.a[1], s.a[2]) * 180 / M_PI, 30, 0.1));

    hold(30, -40, 0);
    now += 5000 * ms;
    s = measure();
    check("round Y as well", near(atan2(-s.a[0], hypot(s.a[1], s.a[2])) * 180 / M_PI, -40, 0.1) && near(atan2(s.a[1], s.a[2]) * 180 / M_PI, 30, 0.1));
    hold(0, 0, 0), now += 5000 * ms, measure();
    hold(0, 0, 90), now += 100 * ms;
    s = measure();
    check("round Z only the gyroscope sees it", s.w[2] > 40 && near(s.a[2], 1) && s.w[0] == 0);
    now += 5000 * ms;

    // Round one of its own axes while it is tilted. Only that axis turns, although all three angles change.
    write(0x1C, 0x00);
    hold(0, 60, 0), now += 5000 * ms, measure();
    const double cy = cos(M_PI / 3), sy = sin(M_PI / 3), cz = cos(M_PI / 6), sz = sin(M_PI / 6);
    hold(atan2(sy * sz, cy) * 180 / M_PI, asin(sy * cz) * 180 / M_PI, atan2(sz, cy * cz) * 180 / M_PI);
    double round_z = 0, others = 0;
    for (int i = 0; i < 2000; i++) {
        now += ms;
        s = measure();
        round_z += s.w[2] * 0.001, others = fmax(others, fmax(fabs(s.w[0]), fabs(s.w[1])));
    }
    check("round its own Z while it is tilted", near(round_z, 30, 0.6) && others < 0.5);

    // Upside down, and on in the same direction.
    hold(170, 0, 0), now += 5000 * ms, measure();
    hold(-170, 0, 0), sum = 0;
    for (int i = 0; i < 1000; i++) now += ms, sum += measure().w[0] * 0.001;
    check("past upside down it takes the short way", near(sum, 20, 0.6));
    hold(180, 0, 0), now += 5000 * ms;
    check("upside down: 1 g downwards", near(measure().a[2], -1));
    hold(0, 0, 90), now += 5000 * ms, measure();

    // In the hand: moved to the right by 5 cm and back, four times a second. It is still turned round Z by 90 degrees,
    // so its Y points to the left. In a range that is large enough.
    write(0x1C, 0x08);
    double low = 9, high = -9, across = 0;
    for (int i = 0; i < 1000; i++) {
        if (i % 125 == 0) {
            const double place[3] = {i % 250 ? 50.0 : 0.0, 0, 0};
            mpu6050_move_to(&mpu, place, 60);
        }
        now += ms;
        s = measure(8192);
        low = fmin(low, s.a[1]), high = fmax(high, s.a[1]), across = fmax(across, fabs(s.a[0]));
    }
    check("shaken by hand: jolts both ways, along the right axis", low < -1 && high > 1 && high < 4 && across < 0.01);
    now += 3000 * ms;
    s = measure(8192);
    check("then it rests", near(s.a[1], 0) && near(s.a[2], 1));

    // The same way in one piece, but slowly.
    const double far[3] = {50, 0, 0}, home[3] = {0, 0, 0};
    mpu6050_move_to(&mpu, home, 500), now += 2000 * ms, measure();
    mpu6050_move_to(&mpu, far, 500);
    double most_felt = 0;
    for (int i = 0; i < 1000; i++) {
        now += ms;
        most_felt = fmax(most_felt, fabs(measure(8192).a[1]));
    }
    check("moved slowly: hardly anything", most_felt > 0.05 && most_felt < 0.3);
    mpu6050_move_to(&mpu, home, 500), now += 2000 * ms, measure();

    mpu6050_shake(&mpu);
    low = 9, high = -9;
    for (int i = 0; i < 1500; i++) {
        now += ms;
        s = measure(8192);
        low = fmin(low, s.a[1]), high = fmax(high, s.a[1]);
    }
    check("shaken: more than 1 g both ways, and then it rests", low < -1 && high > 1 && near(s.a[1], 0));

    const double above[3] = {0, 0, 120};
    mpu6050_move_to(&mpu, above, 800), now += 2000 * ms, measure();
    mpu6050_drop(&mpu);
    int weightless = 0;
    double hardest = 0;
    for (int i = 0; i < 1500; i++) {
        now += ms;
        s = measure(8192);
        if (hypot(hypot(s.a[0], s.a[1]), s.a[2]) < 0.05) weightless++;
        hardest = fmax(hardest, s.a[2]);
    }
    check("dropped: no weight for as long as a fall of one metre takes", weightless > 440 && weightless < 465);
    check("then it hits the table, and lies still", hardest > 3.9 && near(s.a[2], 1));
    mpu6050_move_to(&mpu, home, 1);
    most_felt = 0;
    for (int i = 0; i < 300; i++) now += ms, most_felt = fmax(most_felt, fabs(measure(8192).a[2] - 1));
    check("it is on the table then, and not where the hand was", most_felt < 0.01);

    // A movement that is known beforehand: pushed to the right, and then tipped round X by 90 degrees in half a second.
    hold(0, 0, 90), now += 5000 * ms, measure();
    std::vector<short> movement;
    for (int i = 0; i <= 200; i++) {
        const int tipped = i < 100 ? 0 : i < 150 ? (i - 100) * 180 : 9000;
        for (int value : {i >= 20 && i < 60 ? 500 : 0, 0, 0, tipped, 0, 0}) movement.push_back(value);
    }
    check("nothing is played yet", mpu6050_played(&mpu) < 0);
    mpu6050_play(&mpu, movement);
    check("it begins at the beginning", mpu6050_played(&mpu) == 0);
    now += 400 * ms, s = measure(8192);
    check("pushed to the right, which is where its -Y points", near(s.a[1], -0.5) && near(s.a[2], 1) && mpu6050_played(&mpu) == 400);
    now += 850 * ms, s = measure(8192);
    // It was turned by 90 degrees round Z, so that the table's X is its -Y.
    check("tipped with the body, and not round its own X", near(s.w[1], -180, 1) && near(s.w[0], 0, 0.1) && near(s.a[2], sqrt(0.5), 0.02));
    now += 600 * ms, s = measure(8192);
    check("then it lies on its side", near(s.a[2], 0) && near(s.a[0], 1) && s.w[1] == 0);
    now += 200 * ms, s = measure(8192);
    check("it is over", mpu6050_played(&mpu) < 0);
    now += 100 * ms;
    check("and it is turned back as a hand does", measure(8192).w[1] > 20);
    now += 3000 * ms, s = measure(8192);
    check("to how it is held", near(s.a[2], 1) && near(s.w[1], 0));
    mpu6050_play(&mpu, movement), now += 1700 * ms, measure();
    mpu6050_play(&mpu, {}), now += 3000 * ms;
    check("it can be stopped", mpu6050_played(&mpu) < 0 && near(measure(8192).a[2], 1));

    write(0x1C, 0x10), write(0x1B, 0x18);  // 8 g and 2000 degrees a second
    check("in other ranges", near(measure(4096, 16.4).a[2], 1));
    write(0x3F, 0x12), write(0x75, 0);
    check("what is measured can't be written", near(measure(4096, 16.4).a[2], 1) && read(0x75, 1)[0] == 0x68);
    write(0xF0, 0x55);
    check("nothing is outside its memory", read(0xF0, 3) == std::vector<int>({0, 0, 0}));
    write(0x6B, 0x80);
    check("a reset puts it to sleep, in the first range", read(0x6B, 1)[0] == 0x40 && read(0x1C, 1)[0] == 0 && measure().a[2] == 0);
    printf(failed ? "test_mpu: %i FAILED\n" : "test_mpu: all passed\n", failed);
    return failed != 0;
}
