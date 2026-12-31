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

// Sensors that answer: once a pin has been at a level for long enough and leaves it, another pin (or the same one) goes
// up and down at set times. An ultrasonic sensor and a DHT11 are of this kind. No emulator needed, so it can be tested
// alone.

#ifndef JUMPER_ANSWER_H
#define JUMPER_ANSWER_H

#include <stdint.h>
#include <vector>

struct jumper_answer_t {
    int watch = 0;  // the pin that asks, or 0 if there is no sensor
    int pin = 0;    // the one that answers
    bool level = false;
    uint64_t least = 0;           // the pin that asks was at that level for this long, in ns
    bool rest = false;            // the level while it doesn't answer
    std::vector<uint32_t> times;  // in ns: how long it still rests, and then how long each level lasts

    // what it is doing
    int seen = -1;
    uint64_t since = 0;
    std::vector<uint32_t> playing;  // times may be changed meanwhile
    size_t next = 0;
    bool now = false;
    uint64_t due = 0;  // when the level changes next, or 0
};

// Notes the level of a pin. Returns true if an answer begins; it then goes on at due.
bool jumper_answer_see(jumper_answer_t* answer, int pin, int level, uint64_t ns);

// Changes the level if it is time. Returns true if it did, and now is the new one.
bool jumper_answer_step(jumper_answer_t* answer, uint64_t ns);

#endif  // JUMPER_ANSWER_H
