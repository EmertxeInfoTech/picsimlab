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

// Every change of up to eight pins, with its time, for a logic analyser. No emulator needed, so it can be tested alone.

#ifndef JUMPER_TRACE_H
#define JUMPER_TRACE_H

#include <stdint.h>
#include <deque>
#include <string>
#include <vector>

#define JUMPER_TRACE_PINS 8

struct jumper_trace_t {
    struct change_t {
        uint64_t ns;
        uint8_t channel;
        bool level;
    };
    std::vector<int> pins;
    std::vector<int> levels;  // as last seen, or -1
    std::deque<change_t> changes;
    uint64_t last = 0;
    unsigned int lost = 0;
};

void jumper_trace_start(jumper_trace_t* trace, const std::vector<int>& pins);

// Notes a level if it is new.
void jumper_trace_see(jumper_trace_t* trace, int pin, int level, uint64_t ns);

// Takes the oldest changes out, as "base=<ns> lost=<count> <changes>". Each change is the time since the one before in
// hexadecimal, and a letter: g to n for the pins going low, G to N for going high.
std::string jumper_trace_read(jumper_trace_t* trace, unsigned int most);

#endif  // JUMPER_TRACE_H
