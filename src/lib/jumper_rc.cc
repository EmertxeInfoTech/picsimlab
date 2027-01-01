/* ########################################################################

   PICSimLab - Programmable IC Simulator Laboratory

   ########################################################################

   Copyright (c) : 2026  Emertxe Information Technologies

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2, or (at your option)
   any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.

   ######################################################################## */

#include "jumper_rc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN_
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <deque>
#include <map>
#include <memory>
#include <mutex>

#include "../sim_backend/bsim_jumper_avr.h"
#include "../sim_backend/bsim_qemu.h"
#include "jumper_answer.h"
#include "jumper_inputs.h"
#include "jumper_lit.h"
#include "jumper_net.h"
#include "jumper_trace.h"
#include "jumper_wave.h"
#include "../devices/lcd_hd44780.h"
#include "../devices/lcd_ssd1306.h"
#include "../parts/input_MPU6050.h"
#include "../parts/other_RTC_ds1307.h"
#include "../parts/other_MI2C_24CXXX.h"
#include "spareparts.h"
#include "picsimlab.h"

#define UARTS 3
#define UART_BUFFER 4096
#define UART_READ_MAX 1024  // bytes in one reply

struct uart_link_t {
    std::deque<uint8_t> sent;  // by the program
    unsigned int lost = 0;
    std::deque<uint8_t> waiting;  // for the program
    bool busy = false;            // a byte is on its way
};

// The emulator runs on its own thread, so everything below is shared with it.
static std::mutex mutex;
static uart_link_t uarts[UARTS];
static std::map<int, jumper_wave_t> waves;  // by pin number
static std::map<std::string, jumper_lit_t> lits;  // by the pins, as given
static jumper_trace_t trace;
static std::atomic<bool> tracing(false);
std::atomic<bool> jumper_active(false);

#define PINS 48
static std::atomic<char> drives[PINS];         // what is put on each pin; 0 is nothing
static std::atomic<char> nets[PINS];            // which others a pin is joined to; 0 is none
static std::atomic<bool> joined(false);        // any at all
static std::atomic<bool> inputs_active(false);  // once Jumper has driven a pin; until then PICSimLab's parts do
static std::atomic<bool> inputs_unknown(true);  // after a restart the emulator may still have the old levels

static void deliver(void* opaque);

// Sensors that answer. Whoever uses them holds the emulator's lock.
#define ANSWERS 8
static jumper_answer_t answers[ANSWERS];
static bool answering = false;  // any at all
uint64_t jumper_avr_answer_due = UINT64_MAX;

// The chip stands still, or runs on this thread, while one of these is there.
struct chip_lock_t {
    chip_lock_t() {
        if (jumper_avr) {
            jumper_parts_lock.lock();
        } else {
            qemu_mutex_lock_iothread();
        }
    }
    ~chip_lock_t() {
        if (jumper_avr) {
            jumper_parts_lock.unlock();
        } else {
            qemu_mutex_unlock_iothread();
        }
    }
};

static uint64_t chip_now(void) {
    return jumper_avr ? jumper_avr_now() : qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
}

static void answer_due(void* opaque);
static bool is_esp32(const board* Board);

static void schedule_answer(jumper_answer_t* answer) {
    if (jumper_avr) {
        jumper_avr_answer_due = UINT64_MAX;
        for (const jumper_answer_t& other : answers) {
            if (other.due) {
                const uint64_t cycle = (uint64_t)(other.due * (jumper_avr->frequency / 1e9)) + 1;
                jumper_avr_answer_due = std::min(jumper_avr_answer_due, cycle);
            }
        }
        return;
    }
    static QEMUTimer* timers[ANSWERS];
    QEMUTimer*& timer = timers[answer - answers];
    if (!timer) {
        timer = (QEMUTimer*)calloc(1, sizeof(QEMUTimer));
        timer_init_full(timer, NULL, QEMU_CLOCK_VIRTUAL, 1, 0, answer_due, answer);
    }
    if (answer->due) {
        timer_mod_ns(timer, answer->due);
    }
    if (is_esp32(PICSimLab.GetBoard())) {
        *qemu_picsimlab_get_internals(QEMU_INTERNAL_STEADY) =
            std::any_of(answers, answers + ANSWERS, [](const jumper_answer_t& other) { return other.due != 0; });
    }
}

// A pin has this level now. The sensors that wait for it may begin to answer.
static void ask(int pin, int level, uint64_t now) {
    if (!answering) {
        return;
    }
    for (jumper_answer_t& answer : answers) {
        if (answer.watch && jumper_answer_see(&answer, pin, level, now)) {
            schedule_answer(&answer);
        }
    }
}

// It is time for the next change of an answer.
static void answer_due(void* opaque) {
    jumper_answer_t* answer = (jumper_answer_t*)opaque;
    const uint64_t at = answer->due;
    if (jumper_answer_step(answer, chip_now())) {
        drives[answer->pin - 1] = answer->now ? '1' : '0';
        jumper_inputs();
        jumper_pin_set(answer->pin, PICSimLab.GetBoard()->MGetPinsValues()[answer->pin - 1].value, at);
    }
    schedule_answer(answer);
}

void jumper_answers(void) {
    if (!answering) {
        return;
    }
    const uint64_t now = chip_now();
    for (jumper_answer_t& answer : answers) {
        while (answer.due && answer.due <= now) {
            answer_due(&answer);
        }
    }
}

void jumper_avr_answer(void) {
    jumper_avr_answer_due = UINT64_MAX;
    for (jumper_answer_t& answer : answers) {
        if (answer.due) {
            answer_due(&answer);
        }
    }
}

static uint64_t avr_uart_due = 0;  // when the next byte has arrived, in clock cycles

// Starts the next byte. The caller holds the emulator's lock.
static void schedule(int id) {
    if (jumper_avr) {
        const int half = jumper_avr->data[0xC0] & 2 ? 8 : 16;  // U2X0
        const int divider = (jumper_avr->data[0xC5] << 8 | jumper_avr->data[0xC4]) + 1;
        avr_uart_due = jumper_avr_cycles + 10ULL * half * divider;
        return;
    }
    static QEMUTimer* timers[UARTS];
    if (!timers[id]) {
        timers[id] = (QEMUTimer*)calloc(1, sizeof(QEMUTimer));
        timer_init_full(timers[id], NULL, QEMU_CLOCK_VIRTUAL, 1, 0, deliver, &uarts[id]);
    }
    const uint32_t baud = *qemu_picsimlab_get_internals(QEMU_INTERNAL_UART0_BAUD + id);
    const int64_t byte_ns = 10000000000LL / (baud ? baud : 115200);  // start bit, 8 data bits, stop bit
    timer_mod_ns(timers[id], qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL) + byte_ns);
}

void jumper_uart_sent(int id, uint8_t value) {
    if (id < 0 || id >= UARTS) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex);
    if (uarts[id].sent.size() < UART_BUFFER) {
        uarts[id].sent.push_back(value);
    } else {
        uarts[id].lost++;
    }
}

void jumper_uart_reset(void) {
    inputs_unknown = true;
    std::lock_guard<std::mutex> lock(mutex);
    for (uart_link_t& uart : uarts) {
        uart.sent.clear();
        uart.lost = 0;
        uart.waiting.clear();
    }
}

void jumper_step(const picpin* pins, uint64_t inc_ns, uint64_t now_ns) {
    if (answering) {
        for (const jumper_answer_t& answer : answers) {
            if (answer.watch) {
                ask(answer.watch, pins[answer.watch - 1].value, now_ns);
            }
        }
    }
    std::lock_guard<std::mutex> lock(mutex);
    for (auto& lit : lits) {
        jumper_lit_step(&lit.second, pins, inc_ns);
    }
    // What the program doesn't set itself: inputs, and the pins of timers.
    for (int pin : trace.pins) {
        jumper_trace_see(&trace, pin, pins[pin - 1].value, now_ns);
    }
    for (auto& wave : waves) {
        jumper_wave_step(&wave.second, pins[wave.first - 1].value, inc_ns);
    }
}

void jumper_pin_set(int pin, int level, uint64_t now_ns) {
    if (tracing) {
        std::lock_guard<std::mutex> lock(mutex);
        jumper_trace_see(&trace, pin, level, now_ns);
    }
    ask(pin, level, now_ns);
    if (joined) {
        jumper_inputs();  // another pin may be waiting for this one, with an interrupt
    }
}

int jumper_avr_receive(void) {
    if (!uarts[0].busy || jumper_avr_cycles < avr_uart_due) {
        return -1;
    }
    std::lock_guard<std::mutex> lock(mutex);
    uart_link_t& uart = uarts[0];
    if (uart.waiting.empty()) {
        uart.busy = false;
        return -1;
    }
    const uint8_t byte = uart.waiting.front();
    uart.waiting.pop_front();
    schedule(0);
    return byte;
}

void jumper_avr_edges(const picpin* pins) {
    const uint64_t now = jumper_avr_now();
    for (const jumper_answer_t& answer : answers) {
        if (answer.watch) {
            ask(answer.watch, pins[answer.watch - 1].value, now);
        }
    }
    std::lock_guard<std::mutex> lock(mutex);
    for (int pin : trace.pins) {
        jumper_trace_see(&trace, pin, pins[pin - 1].value, now);
    }
    for (auto& wave : waves) {
        wave.second.now = now;
        jumper_wave_step(&wave.second, pins[wave.first - 1].value, 0);
    }
}

void jumper_avr_sample(const picpin* pins, uint64_t inc_ns) {
    std::lock_guard<std::mutex> lock(mutex);
    for (auto& lit : lits) {
        jumper_lit_step(&lit.second, pins, inc_ns);
    }
}

// The same as jumper_inputs, for the other chip.
static void avr_inputs(void) {
    board* Board = PICSimLab.GetBoard();
    const picpin* pins = Board->MGetPinsValues();
    const int count = Board->MGetPinCount();
    const uint64_t now = jumper_avr_now();
    char pulls[PINS];
    jumper_net_t levels[PINS + 1];
    for (int i = 0; i < count; i++) {
        pulls[i] = jumper_avr_pull(i + 1);
        if (nets[i]) {
            jumper_net_add(&levels[(int)nets[i]], drives[i] ? drives[i].load() : 'z', pulls[i], false, pins[i].value);
        }
    }
    for (int i = 0; i < count; i++) {
        if (pulls[i] == '-' || drives[i] == 'p') {
            continue;
        }
        const char pull = pulls[i] == 'a' ? 'f' : pulls[i];
        const int level = nets[i] ? jumper_net_level(&levels[(int)nets[i]], now)
                                  : jumper_input_level(drives[i] ? drives[i].load() : 'z', pull, now);
        if (pins[i].value != level) {
            Board->MSetPin(i + 1, level);
            ask(i + 1, level, now);
        }
    }
}

// Runs in the emulator when the next byte has had time to arrive. jumper_step can't do this: it
// is called in bursts, so a whole message would arrive before the program could read any of it.
static void deliver(void* opaque) {
    const int id = (uart_link_t*)opaque - uarts;
    uint8_t byte;
    {
        std::lock_guard<std::mutex> lock(mutex);
        uart_link_t& uart = uarts[id];
        if (uart.waiting.empty()) {
            uart.busy = false;
            return;
        }
        byte = uart.waiting.front();
        uart.waiting.pop_front();
    }
    // Not while holding the lock: the program may answer at once.
    qemu_picsimlab_uart_receive(id, &byte, 1);
    schedule(id);
}

static std::string format(const char* text, unsigned long long a, unsigned long long b = 0, unsigned long long c = 0,
                          unsigned long long d = 0) {
    char line[200];
    snprintf(line, sizeof(line), text, a, b, c, d);
    return line;
}

// Reads one of the chip's registers. The emulator has no call for that, but its flash reader takes any address.
static uint32_t read_register(uint32_t address) {
    uint32_t value = 0;
    qemu_picsimlab_flash_dump((int64_t)address - 0x08000000, &value, sizeof(value));
    return value;
}

// The pads of the ESP32 whose pull resistors are in its RTC_IO registers. The others have theirs in the IO_MUX.
static const struct esp32_pad_t {
    int io;
    int address;
    uint32_t up, down;
    int channel;  // of the ADC
} ESP32_PADS[] = {
    {36, 0x7C, 0, 0, 0},        {39, 0x7C, 0, 0, 3},
    {34, 0x80, 0, 0, 6},        {35, 0x80, 0, 0, 7},
    {25, 0x84, 1u << 27, 1u << 28, 16}, {26, 0x88, 1u << 27, 1u << 28, 17},
    {33, 0x8C, 1u << 27, 1u << 28, 5}, {32, 0x8C, 1u << 22, 1u << 23, 4},
    {4, 0x94, 1u << 27, 1u << 28, 8},  {0, 0x98, 1u << 27, 1u << 28, 9},
    {2, 0x9C, 1u << 27, 1u << 28, 10},  {15, 0xA0, 1u << 27, 1u << 28, 11},
    {13, 0xA4, 1u << 27, 1u << 28, 12}, {12, 0xA8, 1u << 27, 1u << 28, 13},
    {14, 0xAC, 1u << 27, 1u << 28, 14}, {27, 0xB0, 1u << 27, 1u << 28, 15},
};

static bool is_esp32(const board* Board) {
    static const board* known = NULL;
    static bool answer = false;
    if (Board != known) {
        known = Board;
        answer = const_cast<board*>(Board)->GetProcessorName() == "ESP32";
    }
    return answer;
}

// The IO number of a pin of the ESP32's board, or -1. Its flash memory is on IO6 to IO11.
static int esp32_io(int pin) {
    static signed char ios[PINS];
    static bool named = false;
    if (!named) {
        for (int i = 0; i < PINS; i++) {
            int io;
            const bool usable = sscanf(PICSimLab.GetBoard()->MGetPinName(i + 1).c_str(), "IO%i", &io) == 1 && (io < 6 || io > 11);
            ios[i] = usable ? io : -1;
        }
        named = true;
    }
    return ios[pin - 1];
}

// The pull resistor of a pin of the ESP32: u, d, f for neither, or a if it is measured.
static char esp32_pull(int io) {
    const uint32_t* pads = qemu_picsimlab_get_internals(QEMU_INTERNAL_RTCIO);
    for (const esp32_pad_t& pad : ESP32_PADS) {
        if (pad.io == io) {
            const uint32_t value = pads[pad.address / 4];
            const bool measured = *qemu_picsimlab_get_internals(QEMU_INTERNAL_MEASURED) >> pad.channel & 1;
            return value & pad.up ? 'u' : value & pad.down ? 'd' : measured ? 'a' : 'f';
        }
    }
    const uint32_t value = qemu_picsimlab_get_internals(QEMU_INTERNAL_IOMUX_GPIOS)[io];
    return value & (1 << 8) ? 'u' : value & (1 << 7) ? 'd' : 'f';
}

struct port_t {
    uint32_t cr[2];
    uint32_t odr;
};

static char pull_of(board* Board, int pin, const port_t* ports) {
    // named like PA0 or PC13
    const std::string name = Board->MGetPinName(pin);
    char port;
    unsigned int bit;
    if (sscanf(name.c_str(), "P%c%u", &port, &bit) != 2 || port < 'A' || port > 'C' || bit > 15) {
        return '-';
    }
    const port_t& p = ports[port - 'A'];
    return jumper_pull((p.cr[bit / 8] >> (bit % 8 * 4)) & 0xF, (p.odr >> bit) & 1);
}

// Fills in the port (0-2) and bit that a pin has.
static bool port_and_bit(board* Board, int pin, int& port, int& bit) {
    if (jumper_avr) {
        return jumper_avr_usable(pin);
    }
    if (is_esp32(Board)) {
        return esp32_io(pin) >= 0;
    }
    char letter;
    if (sscanf(Board->MGetPinName(pin).c_str(), "P%c%i", &letter, &bit) != 2 || letter < 'A' || letter > 'C') {
        return false;
    }
    port = letter - 'A';
    return bit >= 0 && bit <= 15;
}

// The same as jumper_inputs, for the ESP32.
static void esp32_inputs(board* Board) {
    const picpin* pins = Board->MGetPinsValues();
    const uint64_t now = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    const bool all = inputs_unknown.exchange(false);
    const uint32_t* modes = qemu_picsimlab_get_internals(QEMU_INTERNAL_GPIO_PIN);
    const uint32_t* outputs = qemu_picsimlab_get_internals(QEMU_INTERNAL_GPIO_OUT);
    const bsim_qemu* chip = dynamic_cast<bsim_qemu*>(Board);
    char pulls[PINS];
    jumper_net_t levels[PINS + 1];
    for (int i = 0; i < PINS; i++) {
        const int io = esp32_io(i + 1);
        if (io < 0) {
            continue;
        }
        const bool open_drain = modes[io] & 4;
        pulls[i] = '-';
        // An open-drain output that is high lets go of its wire, so it reads what else is on it.
        if (pins[i].dir != PD_OUT || (open_drain && (outputs[io / 32] >> io % 32 & 1) && (nets[i] || drives[i] == '0' || drives[i] == '1'))) {
            pulls[i] = esp32_pull(io);
        }
        if (nets[i]) {
            jumper_net_add(&levels[(int)nets[i]], drives[i] ? drives[i].load() : 'z', pulls[i], open_drain, pins[i].value);
        }
    }
    for (int i = 0; i < PINS; i++) {
        if (esp32_io(i + 1) < 0 || pulls[i] == '-' || chip->OnI2C(i + 1)) {
            continue;
        }
        const char pull = pulls[i] == 'a' ? 'f' : pulls[i];
        const int level = drives[i] == 'p' ? pins[i].value : nets[i] ? jumper_net_level(&levels[(int)nets[i]], now)
                                  : jumper_input_level(drives[i] ? drives[i].load() : 'z', pull, now);
        if (all) {
            qemu_picsimlab_set_pin(i + 1, level);
        }
        if (pins[i].value != level) {
            Board->MSetPin(i + 1, level);
            ask(i + 1, level, now);
        }
    }
}

bool jumper_has_inputs(void) {
    return inputs_active;
}

void jumper_inputs(void) {
    if (!inputs_active) {
        return;
    }
    if (jumper_avr) {
        avr_inputs();
        return;
    }
    board* Board = PICSimLab.GetBoard();
    if (is_esp32(Board)) {
        esp32_inputs(Board);
        return;
    }
    static signed char ports[PINS], bits[PINS];
    static bool named = false;
    if (!named) {
        for (int i = 0; i < PINS; i++) {
            int port, bit;
            ports[i] = port_and_bit(Board, i + 1, port, bit) ? port : -1;
            bits[i] = bit;
        }
        named = true;
    }
    // CRL, CRH, ODR and the input levels of each port. Not with read_register: a port can't be read while the program reads it.
    const uint32_t* registers[3];
    for (int i = 0; i < 3; i++) {
        registers[i] = qemu_picsimlab_get_internals(0x30 + i);
    }
    const uint64_t now = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    const picpin* pins = Board->MGetPinsValues();
    const bool all = inputs_unknown.exchange(false);
    const auto settings = [&](int i) { return (registers[(int)ports[i]][bits[i] / 8] >> (bits[i] % 8 * 4)) & 0xF; };
    // An open-drain output that is high lets go of its wire, so it reads what else is on it.
    const auto released = [&](int i) {
        return (settings(i) & 3) && (settings(i) & 0xC) == 4 && ((registers[(int)ports[i]][2] >> bits[i]) & 1) &&
               (nets[i] || drives[i] == '0' || drives[i] == '1');
    };
    const auto pull_at = [&](int i) {
        return released(i) ? 'f' : jumper_pull(settings(i), (registers[(int)ports[i]][2] >> bits[i]) & 1);
    };
    jumper_net_t levels[PINS + 1];
    if (joined) {
        for (int i = 0; i < PINS; i++) {
            if (nets[i] && ports[i] >= 0) {
                jumper_net_add(&levels[(int)nets[i]], drives[i] ? drives[i].load() : 'z', pull_at(i), settings(i) & 4,
                               pins[i].value);
            }
        }
    }
    for (int i = 0; i < PINS; i++) {
        if (ports[i] < 0) {
            continue;
        }
        const uint32_t* port = registers[ports[i]];
        const char pull = pull_at(i);
        if (pull == '-') {
            continue;  // an output
        }
        // A part's level only reaches the chip if it differs from what was last on the pin, also from the program itself.
        const int level = drives[i] == 'p' ? pins[i].value : nets[i] ? jumper_net_level(&levels[(int)nets[i]], now)
                                  : jumper_input_level(drives[i] ? drives[i].load() : 'z', pull, now);
        if (all || (int)((port[3] >> bits[i]) & 1) != level) {
            qemu_picsimlab_set_pin(i + 1, level);
        }
        if (all || pins[i].value != level) {
            Board->MSetPin(i + 1, level);
            ask(i + 1, level, now);
        }
    }
}

static bool drive_reply(board* Board, const char* args) {
    int pin, port, bit;
    char drive, extra;
    if (sscanf(args, "%i %c %c", &pin, &drive, &extra) != 2 || pin < 1 || pin > PINS || !strchr("01zfp", drive) ||
        !port_and_bit(Board, pin, port, bit)) {
        return false;
    }
    drives[pin - 1] = drive;
    inputs_active = true;
    chip_lock_t lock;
    jumper_inputs();
    return true;
}

static bool join_reply(board* Board, const char* args) {
    int pin, net, port, bit;
    char extra;
    if (sscanf(args, "%i %i %c", &pin, &net, &extra) != 2 || pin < 1 || pin > PINS || net < 0 || net > PINS ||
        !port_and_bit(Board, pin, port, bit)) {
        return false;
    }
    nets[pin - 1] = net;
    bool any = false;
    for (const auto& number : nets) {
        any |= number != 0;
    }
    joined = any;
    inputs_active = true;
    chip_lock_t lock;
    jumper_inputs();
    return true;
}

static bool answer_reply(board* Board, const char* args) {
    int number, watch, pin, level, rest, port, bit, start = 0;
    unsigned long long least;
    if (sscanf(args, "%i %n", &number, &start) != 1 || number < 1 || number > ANSWERS) {
        return false;
    }
    jumper_answer_t answer;
    if (strcmp(args + start, "off")) {
        int end = 0;
        if (sscanf(args + start, "%i %i %i %llu %i %n", &watch, &pin, &level, &least, &rest, &end) != 5 || !end ||
            watch < 1 || watch > PINS || pin < 1 || pin > PINS || !port_and_bit(Board, watch, port, bit) ||
            !port_and_bit(Board, pin, port, bit)) {
            return false;
        }
        for (const char* text = args + start + end;; text++) {
            char* after;
            const unsigned long ns = strtoul(text, &after, 10);
            if (after == text || ns < 1 || ns > 1000000000 || answer.times.size() >= 128) {
                return false;
            }
            answer.times.push_back(ns);
            text = after;
            if (!*text) {
                break;
            }
            if (*text != ',') {
                return false;
            }
        }
        if (answer.times.size() % 2) {
            return false;
        }
        answer.watch = watch;
        answer.pin = pin;
        answer.level = level;
        answer.least = least;
        answer.rest = rest;
    }
    chip_lock_t lock;
    jumper_answer_t& old = answers[number - 1];
    if (answer.watch && answer.watch == old.watch && answer.pin == old.pin && answer.rest == old.rest) {
        old.level = answer.level;
        old.least = answer.least;
        old.times = answer.times;  // what it is saying now, it finishes
        return true;
    }
    if (old.watch) {
        drives[old.pin - 1] = 'z';
    }
    old = answer;
    answering = false;
    for (const jumper_answer_t& other : answers) {
        answering |= other.watch != 0;
    }
    if (answer.watch) {
        drives[answer.pin - 1] = answer.rest ? '1' : '0';
        inputs_active = true;
        jumper_active = true;
    }
    jumper_inputs();
    if (answer.watch) {
        ask(answer.watch, Board->MGetPinsValues()[answer.watch - 1].value, chip_now());
    }
    return true;
}

// Reads "10,11,12". Returns where it ends, or NULL if it makes no sense.
static const char* read_pins(const char* text, int least, int most, std::vector<int>& pins) {
    for (;;) {
        char* end;
        const long pin = strtol(text, &end, 10);
        if (end == text || pin < least || pin > most || pins.size() >= 16) {
            return NULL;
        }
        pins.push_back(pin);
        if (*end != ',') {
            return end;
        }
        text = end + 1;
    }
}

static bool lit_reply(board* Board, const char* args, std::string& reply) {
    std::vector<int> rows, columns;
    const int most = Board->MGetPinCount();
    const char* rest = read_pins(args, 0, most, rows);
    if (!rest || *rest != ';' || !(rest = read_pins(rest + 1, 0, most, columns)) || *rest) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex);
    if (!lits.count(args)) {
        if (lits.size() >= 8) {
            lits.clear();  // most are of displays that have been wired differently since
        }
        jumper_lit_start(&lits[args], rows, columns);
    }
    jumper_active = true;
    reply = "lit";
    for (int mean : lits[args].mean) {
        reply += format(" %llu", mean);
    }
    return true;
}

static bool trace_reply(board* Board, const char* args, std::string& reply) {
    if (!strcmp(args, "read")) {
        std::unique_ptr<chip_lock_t> hold(jumper_avr ? new chip_lock_t : NULL);  // its time isn't safe to read otherwise
        const uint64_t now = chip_now();
        std::lock_guard<std::mutex> lock(mutex);
        reply = format("trace t=%llu ", now) + jumper_trace_read(&trace, 1000);
        return true;
    }
    if (!strcmp(args, "off")) {
        std::lock_guard<std::mutex> lock(mutex);
        tracing = false;
        jumper_trace_start(&trace, {});
        return true;
    }
    std::vector<int> pins;
    const char* rest = read_pins(args, 1, Board->MGetPinCount(), pins);
    if (!rest || *rest || pins.size() > JUMPER_TRACE_PINS) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex);
    jumper_trace_start(&trace, pins);
    tracing = true;
    jumper_active = true;
    return true;
}

// The controller of a part with a display, or NULL.
static void* display_of(part* Part) {
    for (unsigned int i = 0; i < Part->GetOutputCount(); i++) {
        if (!strcmp(Part->GetOutput(i)->name, "DS_LCD")) {
            return Part->GetOutput(i)->status;
        }
    }
    return NULL;
}

// "oled 0" is answered with what an SSD1306 shows: 8 rows of 128 bytes.
static bool oled_reply(const char* args, std::string& reply) {
    int number;
    char extra;
    uint64_t now;
    {
        std::unique_ptr<chip_lock_t> hold(jumper_avr ? new chip_lock_t : NULL);  // its time isn't safe to read otherwise
        now = chip_now();
    }
    std::lock_guard<std::recursive_mutex> hold(jumper_parts_lock);
    if (sscanf(args, "%i %c", &number, &extra) != 1 || number < 0 || number >= (int)SpareParts.GetCount() ||
        SpareParts.GetPart(number)->GetName() != "LCD ssd1306") {
        return false;
    }
    lcd_ssd1306_t* oled = (lcd_ssd1306_t*)display_of(SpareParts.GetPart(number));
    if (!oled) {
        return false;
    }
    unsigned char dots[1024];
    lcd_ssd1306_scroll(oled, now);
    lcd_ssd1306_dots(oled, dots);
    reply = format("oled on=%llu ", oled->on) + format("contrast=%llu ", oled->contrast);
    for (unsigned char bits : dots) {
        reply += format("%02llx", bits);
    }
    return true;
}

// "tilt 0 30 0 -45" turns an MPU6050 round X, Y and Z, in degrees. "move 0 20 0 5 16" says where the hand that holds it
// goes, in mm, and in how many ms. "move 0 drop" lets it fall, and "move 0 shake" shakes it.
static bool tilt_reply(const char* args, bool move) {
    int number, used = 0, ms = 0;
    double to[3];
    char extra;
    std::unique_ptr<chip_lock_t> chip(jumper_avr ? new chip_lock_t : NULL);  // its time isn't safe to read otherwise
    std::lock_guard<std::recursive_mutex> hold(jumper_parts_lock);
    if (sscanf(args, "%i %n", &number, &used) != 1 || number < 0 || number >= (int)SpareParts.GetCount()) {
        return false;
    }
    cpart_MPU6050* sensor = dynamic_cast<cpart_MPU6050*>(SpareParts.GetPart(number));
    if (!sensor || (move && !sensor->Sensor()->clock)) {
        return false;  // before it is moved, it must be held
    }
    if (move && !strcmp(args + used, "drop")) {
        mpu6050_drop(sensor->Sensor());
    } else if (move && !strcmp(args + used, "shake")) {
        mpu6050_shake(sensor->Sensor());
    } else if (move) {
        if (sscanf(args + used, "%lf %lf %lf %i %c", &to[0], &to[1], &to[2], &ms, &extra) != 4) {
            return false;
        }
        mpu6050_move_to(sensor->Sensor(), to, ms);
    } else if (sscanf(args + used, "%lf %lf %lf %c", &to[0], &to[1], &to[2], &extra) != 3) {
        return false;
    } else {
        mpu6050_hold(sensor->Sensor(), to, chip_now);
    }
    return true;
}

// "play 0 add 03e8..." gives the next moments of a movement, each of six numbers of 16 bits, "play 0 start" plays them,
// "play 0 stop" ends that, and "play 0" says for how many ms it has been played, or -1.
static bool play_reply(const char* args, std::string& reply) {
    static std::vector<short> given;
    int number, used = 0;
    std::unique_ptr<chip_lock_t> chip(jumper_avr ? new chip_lock_t : NULL);
    std::lock_guard<std::recursive_mutex> hold(jumper_parts_lock);
    if (sscanf(args, "%i %n", &number, &used) != 1 || number < 0 || number >= (int)SpareParts.GetCount()) {
        return false;
    }
    cpart_MPU6050* sensor = dynamic_cast<cpart_MPU6050*>(SpareParts.GetPart(number));
    if (!sensor || !sensor->Sensor()->clock) {
        return false;
    }
    const char* what = args + used;
    if (!strncmp(what, "add ", 4)) {
        std::vector<short> more;
        for (const char* hex = what + 4; *hex; hex += 4) {
            unsigned value;
            if (strspn(hex, "0123456789abcdef") < 4 || sscanf(hex, "%4x", &value) != 1) {
                return false;
            }
            more.push_back((short)value);
        }
        if (more.size() % 6 || given.size() + more.size() > 6 * 60000) {  // ten minutes
            return false;
        }
        given.insert(given.end(), more.begin(), more.end());
    } else if (!strcmp(what, "start")) {
        if (given.empty()) {
            return false;
        }
        mpu6050_play(sensor->Sensor(), given);
        given.clear();
    } else if (!strcmp(what, "stop")) {
        given.clear();
        mpu6050_play(sensor->Sensor(), {});
    } else if (*what) {
        return false;
    } else {
        reply = "played=" + std::to_string(mpu6050_played(sensor->Sensor()));
    }
    return true;
}

// "clock 0" says what a DS1307 holds, as 64 bytes in hexadecimal. "clock 0 8000... 90" gives it that back, 90 seconds later.
static bool clock_reply(const char* args, std::string& reply) {
    int number, used = 0;
    std::unique_ptr<chip_lock_t> chip(jumper_avr ? new chip_lock_t : NULL);
    std::lock_guard<std::recursive_mutex> hold(jumper_parts_lock);
    if (sscanf(args, "%i %n", &number, &used) != 1 || number < 0 || number >= (int)SpareParts.GetCount()) {
        return false;
    }
    cpart_RTC_ds1307* part = dynamic_cast<cpart_RTC_ds1307*>(SpareParts.GetPart(number));
    if (!part) {
        return false;
    }
    const char* hex = args + used;
    if (!*hex) {
        reply = "clock=";
        for (unsigned char byte : part->Clock()->data) {
            reply += format("%02llx", byte);
        }
        return true;
    }
    unsigned char data[64];
    unsigned long seconds;
    char extra;
    if (strspn(hex, "0123456789abcdef") != 128 || sscanf(hex + 128, " %lu %c", &seconds, &extra) != 1 || seconds > 400000000) {
        return false;
    }
    for (int i = 0; i < 64; i++) {
        const char pair[3] = {hex[2 * i], hex[2 * i + 1], 0};
        data[i] = strtoul(pair, NULL, 16);
    }
    rtc_ds1307_restore(part->Clock(), data, seconds);
    return true;
}

// "memory 0" says which pages of 256 bytes in a 24Cxx aren't empty, "memory 0 2" gives page 2 in hexadecimal, and
// "memory 0 2 00ff..." puts it there.
static bool memory_reply(const char* args, std::string& reply) {
    const unsigned int size = 256;
    int number, page = -1, used = 0, after = 0;
    std::unique_ptr<chip_lock_t> chip(jumper_avr ? new chip_lock_t : NULL);
    std::lock_guard<std::recursive_mutex> hold(jumper_parts_lock);
    if (sscanf(args, "%i %n", &number, &used) != 1 || number < 0 || number >= (int)SpareParts.GetCount()) {
        return false;
    }
    cpart_MI2C_24CXXX* part = dynamic_cast<cpart_MI2C_24CXXX*>(SpareParts.GetPart(number));
    if (!part) {
        return false;
    }
    mi2c_t* memory = part->Memory();
    const int pages = (memory->SIZE + size - 1) / size;
    if (!args[used]) {
        reply = "pages=";
        for (int i = 0; i < pages; i++) {
            const unsigned char* from = memory->data + i * size;
            const unsigned char* to = memory->data + std::min((i + 1) * size, memory->SIZE);
            if (std::any_of(from, to, [](unsigned char byte) { return byte != 0xFF; })) {
                reply += format(reply.back() == '=' ? "%llu" : ",%llu", i);
            }
        }
        return true;
    }
    if (sscanf(args + used, "%i %n", &page, &after) != 1 || page < 0 || page >= pages || memory->SIZE < size) {
        return false;
    }
    unsigned char* data = memory->data + page * size;
    const char* hex = args + used + after;
    if (!*hex) {
        reply = "page=";
        for (unsigned int i = 0; i < size; i++) {
            reply += format("%02llx", data[i]);
        }
        return true;
    }
    if (strlen(hex) != 2 * size || strspn(hex, "0123456789abcdef") != 2 * size) {
        return false;
    }
    for (unsigned int i = 0; i < size; i++) {
        const char pair[3] = {hex[2 * i], hex[2 * i + 1], 0};
        data[i] = strtoul(pair, NULL, 16);
    }
    return true;
}

static bool lcd_reply(const char* args, std::string& reply) {
    int number, light = 0;
    char extra;
    std::lock_guard<std::recursive_mutex> hold(jumper_parts_lock);
    const int given = sscanf(args, "%i %i %c", &number, &light, &extra);
    if (given < 1 || given > 2 || light < 0 || light >= MAX_PIN_COUNT || number < 0 || number >= (int)SpareParts.GetCount() ||
        SpareParts.GetPart(number)->GetName() != "LCD hd44780") {
        return false;
    }
    const lcd_t* lcd = (const lcd_t*)display_of(SpareParts.GetPart(number));
    if (!lcd) {
        return false;
    }
    char text[80];
    snprintf(text, sizeof(text), "lcd on=%i cursor=%i blink=%i ", (lcd->flags & L_DON) != 0, lcd_cursor(lcd),
             (lcd->flags & L_CBL) != 0);
    reply = text;
    if (light) {
        reply += SpareParts.GetPinsValues()[light - 1].value ? "light=1 " : "light=0 ";
    }
    std::string dots;
    for (int line = 0; line < 2; line++) {
        for (int column = 0; column < 16; column++) {
            unsigned char columns[5];
            reply += format("%02llx", lcd_look(lcd, line, column, columns));
            for (unsigned char bits : columns) {
                dots += format("%02llx", bits);
            }
        }
    }
    reply += ' ' + dots;
    return true;
}

// SDA points inwards for a moment in every byte. To Jumper it is an output all the time.
static bool on_i2c(board* Board, int pin) {
    if (jumper_avr) {
        return jumper_avr_i2c(pin);
    }
    const bsim_qemu* chip = dynamic_cast<bsim_qemu*>(Board);
    return chip && chip->OnI2C(pin);
}

static std::string pins_reply(board* Board) {
    port_t ports[3];
    std::unique_ptr<chip_lock_t> hold(new chip_lock_t);
    jumper_inputs();
    const bool esp32 = is_esp32(Board);
    if (!jumper_avr && !esp32) {
        for (int i = 0; i < 3; i++) {
            const uint32_t base = 0x40010800 + i * 0x400;  // GPIOA, GPIOB, GPIOC
            ports[i] = {{read_register(base), read_register(base + 4)}, read_register(base + 0xC)};
        }
        hold.reset();
    }

    std::string reply = format("t=%llu", chip_now());
    const picpin* pins = Board->MGetPinsValues();
    for (int pin = 1; pin <= (int)Board->MGetPinCount(); pin++) {
        const picpin& p = pins[pin - 1];
        const bool out = p.dir == PD_OUT || on_i2c(Board, pin);
        const int mean = (int)p.oavalue - 55;
        reply += format(out ? " %llu:O:%llu:%llu:" : " %llu:I:%llu:%llu:", pin, p.value != 0, mean < 0 ? 0 : mean);
        reply += out ? '-'
                 : jumper_avr ? jumper_avr_pull(pin)
                 : esp32 ? (esp32_io(pin) < 0 ? '-' : esp32_pull(esp32_io(pin)))
                 : pull_of(Board, pin, ports);
    }
    return reply;
}

static bool wave_reply(board* Board, const char* args, std::string& reply) {
    int pin;
    char extra;
    if (sscanf(args, "%i %c", &pin, &extra) != 1 || pin < 1 || pin > (int)Board->MGetPinCount()) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex);
    const jumper_wave_t& wave = waves[pin];
    reply = format("wave %llu edges=%llu period=%llu high=%llu", pin, wave.edges, wave.period, wave.high);
    jumper_active = true;
    return true;
}

static bool uart_read_reply(const char* args, std::string& reply) {
    int number;
    char extra;
    if (sscanf(args, "%i %c", &number, &extra) != 1 || number < 1 || number > (jumper_avr ? 1 : UARTS)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex);
    uart_link_t& uart = uarts[number - 1];
    reply = format("uart %llu lost=%llu", number, uart.lost);
    uart.lost = 0;
    if (!uart.sent.empty()) {
        reply += ' ';
    }
    for (int i = 0; i < UART_READ_MAX && !uart.sent.empty(); i++) {
        reply += format("%02llx", uart.sent.front());
        uart.sent.pop_front();
    }
    return true;
}

static bool uart_write_reply(const char* args, std::string& reply) {
    int number;
    int start = 0;
    if (sscanf(args, "%i %n", &number, &start) != 1 || number < 1 || number > (jumper_avr ? 1 : UARTS) || !args[start]) {
        return false;
    }
    std::deque<uint8_t> bytes;
    for (const char* hex = args + start; *hex; hex += 2) {
        if (!isxdigit((unsigned char)hex[0]) || !isxdigit((unsigned char)hex[1])) {
            return false;
        }
        const char pair[3] = {hex[0], hex[1], 0};
        bytes.push_back(strtoul(pair, NULL, 16));
    }
    bool fits;
    bool start_sending = false;
    chip_lock_t chip;
    {
        std::lock_guard<std::mutex> lock(mutex);
        uart_link_t& uart = uarts[number - 1];
        fits = uart.waiting.size() + bytes.size() <= UART_BUFFER;
        if (fits) {
            uart.waiting.insert(uart.waiting.end(), bytes.begin(), bytes.end());
            reply = format("queued=%llu", uart.waiting.size());
            start_sending = !uart.busy;
            uart.busy = true;
        }
    }
    if (start_sending) {
        schedule(number - 1);
    }
    return fits;
}

bool jumper_command(const char* command, std::string& reply) {
    if (!strcmp(command, "info")) {
        reply = format("jumper 1 pid=%llu", getpid());
        return true;
    }

    // Everything else needs a running STM32, ESP32 or ATmega328P.
    board* Board = PICSimLab.GetBoard();
    if (!Board || (!jumper_avr && ((Board->GetProcessorName().compare(0, 5, "stm32") && !is_esp32(Board)) || !qemu_clock_get_ns))) {
        return false;
    }
    if (!strcmp(command, "pins")) {
        reply = pins_reply(Board);
        return true;
    }
    if (!strcmp(command, "wifi") && is_esp32(Board)) {
        const uint32_t state = *qemu_picsimlab_get_internals(QEMU_INTERNAL_WIFI);
        reply = format("joined=%llu", state == QEMU_INTERNAL_WIFI_JOINED || state == QEMU_INTERNAL_WIFI_SERVES);
        return true;
    }
    if (!strncmp(command, "drive ", 6)) {
        return drive_reply(Board, command + 6);
    }
    if (!strncmp(command, "answer ", 7)) {
        return answer_reply(Board, command + 7);
    }
    if (!strncmp(command, "join ", 5)) {
        return join_reply(Board, command + 5);
    }
    if (!strncmp(command, "lit ", 4)) {
        return lit_reply(Board, command + 4, reply);
    }
    if (!strncmp(command, "trace ", 6)) {
        return trace_reply(Board, command + 6, reply);
    }
    if (!strncmp(command, "tilt ", 5)) {
        return tilt_reply(command + 5, false);
    }
    if (!strncmp(command, "move ", 5)) {
        return tilt_reply(command + 5, true);
    }
    if (!strncmp(command, "play ", 5)) {
        return play_reply(command + 5, reply);
    }
    if (!strncmp(command, "memory ", 7)) {
        return memory_reply(command + 7, reply);
    }
    if (!strncmp(command, "clock ", 6)) {
        return clock_reply(command + 6, reply);
    }
    if (!strncmp(command, "oled ", 5)) {
        return oled_reply(command + 5, reply);
    }
    if (!strncmp(command, "lcd ", 4)) {
        return lcd_reply(command + 4, reply);
    }
    if (!strncmp(command, "wave ", 5)) {
        return wave_reply(Board, command + 5, reply);
    }
    if (!strncmp(command, "uart read ", 10)) {
        return uart_read_reply(command + 10, reply);
    }
    if (!strncmp(command, "uart write ", 11)) {
        return uart_write_reply(command + 11, reply);
    }
    return false;
}
