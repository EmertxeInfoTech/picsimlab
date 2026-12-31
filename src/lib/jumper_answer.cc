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

#include "jumper_answer.h"

bool jumper_answer_see(jumper_answer_t* answer, int pin, int level, uint64_t ns) {
    if (pin != answer->watch || answer->seen == (level != 0)) {
        return false;
    }
    // The parts see a change up to a step late, so it may seem older than the one before.
    if (ns < answer->since) {
        ns = answer->since;
    }
    const bool asked = answer->seen == answer->level && ns - answer->since >= answer->least;
    answer->seen = level != 0;
    answer->since = ns;
    if (!asked || answer->due || answer->times.empty()) {
        return false;
    }
    answer->playing = answer->times;
    answer->next = 1;
    answer->now = answer->rest;
    answer->due = ns + answer->playing[0];
    return true;
}

bool jumper_answer_step(jumper_answer_t* answer, uint64_t ns) {
    if (!answer->due || ns < answer->due) {
        return false;
    }
    answer->now = !answer->now;
    answer->due = answer->next < answer->playing.size() ? answer->due + answer->playing[answer->next++] : 0;
    return true;
}
