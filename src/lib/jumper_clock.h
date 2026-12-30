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

// Works out how far to run the parts so that they keep time with the chip. No emulator needed, so it can be
// tested alone.

#ifndef JUMPER_CLOCK_H
#define JUMPER_CLOCK_H

#include <stdint.h>

// Returns how many nanoseconds to run the parts, a whole number of steps, and moves *last on by the same
// amount. What doesn't fill a step waits for the next call, so rounding never adds up.
// With one_step_at_least, a step is borrowed from the future if none is due. *last can then be up to 20 steps
// ahead of now; past that, nothing is borrowed.
// After a pause longer than max, the parts skip the rest.
int64_t jumper_time_to_run(int64_t* last, int64_t now, int64_t step, int64_t max, bool one_step_at_least);

#endif  // JUMPER_CLOCK_H
