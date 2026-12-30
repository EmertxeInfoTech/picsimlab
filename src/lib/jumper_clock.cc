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

#include "jumper_clock.h"

// Enough for a keypad scan in one burst. A program that never pauses can't push the parts further ahead.
static const int64_t MAX_STEPS_AHEAD = 20;

int64_t jumper_time_to_run(int64_t* last, int64_t now, int64_t step, int64_t max, bool one_step_at_least) {
    int64_t delta = now - *last;
    if (delta > max) {
        *last = now;
        return max / step * step;
    }
    delta = delta > 0 ? delta / step * step : 0;
    if (!delta && one_step_at_least && *last + step <= now + MAX_STEPS_AHEAD * step) {
        delta = step;
    }
    *last += delta;
    return delta;
}
