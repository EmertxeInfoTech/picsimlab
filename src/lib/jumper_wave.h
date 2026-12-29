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

// Measures signals on pins, and works out pull-up settings. No emulator needed, so it can be tested alone.

#ifndef JUMPER_WAVE_H
#define JUMPER_WAVE_H

#include <stdint.h>

// Start with all fields zero. Times are in nanoseconds of emulated time.
struct jumper_wave_t {
    uint64_t now;
    uint64_t last_rise;
    uint64_t period;  // from the last rise but one to the last rise; 0 until two rises are seen
    uint64_t high;    // length of the last complete pulse; 0 until one is seen
    uint32_t edges;
    int level;
    bool started;
    bool rise_seen;
};

// Tells the recorder that the pin was at this level for the next inc_ns nanoseconds.
void jumper_wave_step(jumper_wave_t* wave, int level, uint64_t inc_ns);

// How an STM32F1 pin is set up, from its four bits in CRL or CRH and its bit in ODR:
// 'u' input pulled up, 'd' pulled down, 'f' floating, 'a' analogue, '-' output.
char jumper_pull(uint32_t cr_nibble, int odr_bit);

#endif  // JUMPER_WAVE_H
