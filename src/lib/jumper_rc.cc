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

#include <deque>
#include <map>
#include <mutex>

#include "../sim_backend/bsim_qemu.h"
#include "jumper_inputs.h"
#include "jumper_wave.h"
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
std::atomic<bool> jumper_active(false);

#define PINS 48
static std::atomic<char> drives[PINS];         // what is put on each pin; 0 is nothing
static std::atomic<bool> inputs_active(false);  // once Jumper has driven a pin; until then PICSimLab's parts do
static std::atomic<bool> inputs_unknown(true);  // after a restart the emulator may still have the old levels

static void deliver(void* opaque);

// Starts the next byte. The caller holds the emulator's lock.
static void schedule(int id) {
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

void jumper_step(const picpin* pins, uint64_t inc_ns) {
    std::lock_guard<std::mutex> lock(mutex);
    for (auto& wave : waves) {
        jumper_wave_step(&wave.second, pins[wave.first - 1].value, inc_ns);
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
    char letter;
    if (sscanf(Board->MGetPinName(pin).c_str(), "P%c%i", &letter, &bit) != 2 || letter < 'A' || letter > 'C') {
        return false;
    }
    port = letter - 'A';
    return bit >= 0 && bit <= 15;
}

void jumper_inputs(void) {
    if (!inputs_active) {
        return;
    }
    board* Board = PICSimLab.GetBoard();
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
    for (int i = 0; i < PINS; i++) {
        if (ports[i] < 0) {
            continue;
        }
        const uint32_t* port = registers[ports[i]];
        const char pull = jumper_pull((port[bits[i] / 8] >> (bits[i] % 8 * 4)) & 0xF, (port[2] >> bits[i]) & 1);
        if (pull == '-') {
            continue;  // an output
        }
        const int level = jumper_input_level(drives[i] ? drives[i].load() : 'z', pull, now);
        if (all || (int)((port[3] >> bits[i]) & 1) != level) {
            qemu_picsimlab_set_pin(i + 1, level);
        }
        if (all || pins[i].value != level) {
            Board->MSetPin(i + 1, level);
        }
    }
}

static bool drive_reply(board* Board, const char* args) {
    int pin, port, bit;
    char drive, extra;
    if (sscanf(args, "%i %c %c", &pin, &drive, &extra) != 2 || pin < 1 || pin > PINS || !strchr("01zf", drive) ||
        !port_and_bit(Board, pin, port, bit)) {
        return false;
    }
    drives[pin - 1] = drive;
    inputs_active = true;
    qemu_mutex_lock_iothread();
    jumper_inputs();
    qemu_mutex_unlock_iothread();
    return true;
}

static std::string pins_reply(board* Board) {
    port_t ports[3];
    qemu_mutex_lock_iothread();
    jumper_inputs();
    for (int i = 0; i < 3; i++) {
        const uint32_t base = 0x40010800 + i * 0x400;  // GPIOA, GPIOB, GPIOC
        ports[i] = {{read_register(base), read_register(base + 4)}, read_register(base + 0xC)};
    }
    qemu_mutex_unlock_iothread();

    std::string reply = format("t=%llu", qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL));
    const picpin* pins = Board->MGetPinsValues();
    for (int pin = 1; pin <= (int)Board->MGetPinCount(); pin++) {
        const picpin& p = pins[pin - 1];
        const bool out = p.dir == PD_OUT;
        const int mean = (int)p.oavalue - 55;
        reply += format(out ? " %llu:O:%llu:%llu:" : " %llu:I:%llu:%llu:", pin, p.value != 0, mean < 0 ? 0 : mean);
        reply += out ? '-' : pull_of(Board, pin, ports);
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
    if (sscanf(args, "%i %c", &number, &extra) != 1 || number < 1 || number > UARTS) {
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
    if (sscanf(args, "%i %n", &number, &start) != 1 || number < 1 || number > UARTS || !args[start]) {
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
    qemu_mutex_lock_iothread();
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
    qemu_mutex_unlock_iothread();
    return fits;
}

bool jumper_command(const char* command, std::string& reply) {
    if (!strcmp(command, "info")) {
        reply = format("jumper 1 pid=%llu", getpid());
        return true;
    }

    // Everything else needs a running STM32.
    board* Board = PICSimLab.GetBoard();
    if (!Board || Board->GetProcessorName().compare(0, 5, "stm32") || !qemu_clock_get_ns) {
        return false;
    }
    if (!strcmp(command, "pins")) {
        reply = pins_reply(Board);
        return true;
    }
    if (!strncmp(command, "drive ", 6)) {
        return drive_reply(Board, command + 6);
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
