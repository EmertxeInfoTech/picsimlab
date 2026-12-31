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
//   jumper drive <pin> <0|1|z|f|p>  puts a level on an input; z takes it off, f leaves a loose wire that picks up noise,
//                               and p leaves the pin to PICSimLab's parts.
//                               From the first of these on, inputs also follow their pull resistors.
//   jumper join <pin> <net>     joins the pin to all others of the same net (1-48), as a wire does; 0 takes it out
//   jumper lit <pins>;<pins>    lit <mean 0-200>... for each pair of a row and a column, row by row: how much of the
//                               time both are high. The first call for these pins starts measuring. Pin 0 is always high.
//   jumper trace <pins>         records every change of up to eight pins
//   jumper trace off            stops that
//   jumper wifi                 joined=1 if the ESP32's program is on the Wi-Fi
//   jumper trace read           trace t=<ns now> base=<ns> lost=<count> <changes>, as in jumper_trace.h
//   jumper lcd <part> [<pin>]   lcd on=<0|1> cursor=<place 0-31, or -1> blink=<0|1> <32 characters> <5 columns of dots for
//                               each>, both in hexadecimal; the lowest bit of a column is at the top.
//                               With the pin that its light is on, light=<0|1> comes after blink
//   jumper answer <1-8> <pin that asks> <pin that answers> <level> <ns> <level at rest> <ns>,<ns>...
//                               a sensor: once the first pin has been at the level for this long and leaves it, the
//                               other one still rests for the first of the times, and then changes after each of them.
//                               An even count, so that it ends at rest. Both can be the same pin.
//   jumper answer <1-8> off     takes the sensor away
//   jumper wave <pin>           wave <pin> edges=<count> period=<ns> high=<ns>; the first call starts measuring
//   jumper uart read <1-3>      uart <n> lost=<count> <hex bytes the program has sent>
//   jumper uart write <1-3> <hex bytes for the program>
//
// Only for STM32 boards and the ESP32 DevKitC, run by qemu, and for the ATmega328P run by simavr, which has one UART.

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

// True once something is being measured.
extern std::atomic<bool> jumper_active;

// Call for every step of emulated time while jumper_active is true.
void jumper_step(const picpin* pins, uint64_t inc_ns, uint64_t now_ns);

// The program has set a pin, at exactly this time. The caller holds the emulator's lock.
void jumper_pin_set(int pin, int level, uint64_t now_ns);

// Puts on every input what it should read now. The emulator calls this before the program reads a port and after it
// has set one up. The caller holds the emulator's lock.
void jumper_inputs(void);

// Jumper puts the levels on the inputs, so the board leaves them alone.
bool jumper_has_inputs(void);

// Call before the program reads a pin. Without a fixed speed the emulator's timers come late by as long as the computer
// takes to wake up, so sensors that answer with short pulses are brought up to date here. The caller holds the emulator's lock.
void jumper_answers(void);

// For the ATmega328P. The caller holds jumper_parts_lock.
void jumper_avr_edges(const picpin* pins);                    // some pin has changed, while jumper_active is true
void jumper_avr_sample(const picpin* pins, uint64_t inc_ns);  // call this at equal times
extern uint64_t jumper_avr_answer_due;                         // in clock cycles
void jumper_avr_answer(void);                                  // call this then
int jumper_avr_receive(void);                                 // a byte that has just arrived for the program, or -1

#endif  // JUMPER_RC_H
