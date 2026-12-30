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

// Remote control commands for Jumper, which shows the board and parts itself and uses PICSimLab as its engine:
//
//   jumper info                 jumper 1 pid=<process id>
//   jumper pins                 t=<ns> then <pin>:<I|O>:<level>:<mean 0-200>:<pull> for each pin
//   jumper drive <pin> <0|1|z|f>  puts a level on an input; z takes it off, f leaves a loose wire that picks up noise.
//                               From the first of these on, inputs also follow their pull resistors.
//   jumper wave <pin>           wave <pin> edges=<count> period=<ns> high=<ns>; the first call starts measuring
//   jumper uart read <1-3>      uart <n> lost=<count> <hex bytes the program has sent>
//   jumper uart write <1-3> <hex bytes for the program>
//
// Only for STM32 boards run by qemu.

#ifndef JUMPER_RC_H
#define JUMPER_RC_H

#include <picsim/picsim.h>
#include <stdint.h>
#include <atomic>
#include <string>

// Runs one command, given without "jumper". Returns false if it makes no sense.
bool jumper_command(const char* command, std::string& reply);

// The program sent a byte on UART id (0-2).
void jumper_uart_sent(int id, uint8_t value);

// The chip is about to restart: forget text the old run sent or was waiting for.
void jumper_uart_reset(void);

// True once a wave is being measured.
extern std::atomic<bool> jumper_active;

// Call for every step of emulated time while jumper_active is true.
void jumper_step(const picpin* pins, uint64_t inc_ns);

// Puts on every input what it should read now. The emulator calls this before the program reads a port and after it
// has set one up. The caller holds the emulator's lock.
void jumper_inputs(void);

#endif  // JUMPER_RC_H
