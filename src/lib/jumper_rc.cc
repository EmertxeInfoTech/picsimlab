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
#include "jumper_wave.h"
#include "picsimlab.h"

#define UARTS 3
#define UART_BUFFER 4096
#define UART_READ_MAX 1024  // bytes in one reply

struct uart_link_t {
    std::deque<uint8_t> sent;  // by the program
    unsigned int lost = 0;
    std::deque<uint8_t> waiting;  // for the program
    uint64_t next_ns = 0;         // until the next waiting byte arrives
};

// The emulator runs on its own thread, so everything below is shared with it.
static std::mutex mutex;
static uart_link_t uarts[UARTS];
static std::map<int, jumper_wave_t> waves;  // by pin number
std::atomic<bool> jumper_active(false);

static void update_active(void) {
    bool active = !waves.empty();
    for (const uart_link_t& uart : uarts) {
        active |= !uart.waiting.empty();
    }
    jumper_active = active;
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
    std::lock_guard<std::mutex> lock(mutex);
    for (uart_link_t& uart : uarts) {
        uart = uart_link_t();
    }
    update_active();
}

void jumper_step(const picpin* pins, uint64_t inc_ns) {
    int arrived[UARTS];
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto& wave : waves) {
            jumper_wave_step(&wave.second, pins[wave.first - 1].value, inc_ns);
        }
        for (int id = 0; id < UARTS; id++) {
            uart_link_t& uart = uarts[id];
            arrived[id] = -1;
            if (uart.waiting.empty()) {
                continue;
            }
            if (uart.next_ns > inc_ns) {
                uart.next_ns -= inc_ns;
                continue;
            }
            arrived[id] = uart.waiting.front();
            uart.waiting.pop_front();
            uint32_t baud = *qemu_picsimlab_get_internals(QEMU_INTERNAL_UART0_BAUD + id);
            uart.next_ns = baud ? 10000000000ULL / baud : 0;  // start bit, 8 data bits, stop bit
            update_active();
        }
    }
    // Not while holding the lock: the program may answer at once.
    for (int id = 0; id < UARTS; id++) {
        if (arrived[id] >= 0) {
            uint8_t byte = arrived[id];
            qemu_picsimlab_uart_receive(id, &byte, 1);
        }
    }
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

static std::string pins_reply(board* Board) {
    port_t ports[3];
    qemu_mutex_lock_iothread();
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
    update_active();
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
    std::lock_guard<std::mutex> lock(mutex);
    uart_link_t& uart = uarts[number - 1];
    if (uart.waiting.size() + bytes.size() > UART_BUFFER) {
        return false;
    }
    uart.waiting.insert(uart.waiting.end(), bytes.begin(), bytes.end());
    reply = format("queued=%llu", uart.waiting.size());
    update_active();
    return true;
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
