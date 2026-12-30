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

#include "jumper_trace.h"
#include <stdio.h>

static const unsigned int MOST_KEPT = 32768;

void jumper_trace_start(jumper_trace_t* trace, const std::vector<int>& pins) {
    *trace = jumper_trace_t();
    trace->pins = pins;
    trace->levels.assign(pins.size(), -1);
}

void jumper_trace_see(jumper_trace_t* trace, int pin, int level, uint64_t ns) {
    for (size_t i = 0; i < trace->pins.size(); i++) {
        if (trace->pins[i] != pin || trace->levels[i] == (level != 0)) {
            continue;
        }
        trace->levels[i] = level != 0;
        // The parts see a change up to a step late, so it may seem older than one of the program's.
        if (ns < trace->last) {
            ns = trace->last;
        }
        trace->last = ns;
        if (trace->changes.size() >= MOST_KEPT) {
            trace->changes.pop_front();  // the newest matter most
            trace->lost++;
        }
        trace->changes.push_back({ns, (uint8_t)i, level != 0});
    }
}

std::string jumper_trace_read(jumper_trace_t* trace, unsigned int most) {
    char text[64];
    uint64_t before = trace->changes.empty() ? trace->last : trace->changes.front().ns;
    snprintf(text, sizeof(text), "base=%llu lost=%u ", (unsigned long long)before, trace->lost);
    std::string reply = text;
    trace->lost = 0;
    for (unsigned int i = 0; i < most && !trace->changes.empty(); i++) {
        const jumper_trace_t::change_t& change = trace->changes.front();
        snprintf(text, sizeof(text), "%llx%c", (unsigned long long)(change.ns - before),
                 (change.level ? 'G' : 'g') + change.channel);
        reply += text;
        before = change.ns;
        trace->changes.pop_front();
    }
    return reply;
}
