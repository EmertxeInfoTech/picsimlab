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

// How long each light of a matrix is on: a light has a row and a column, and is on while both are high.
// Displays whose digits take turns are such a matrix. No emulator needed, so it can be tested alone.

#ifndef JUMPER_LIT_H
#define JUMPER_LIT_H

#include <picsim/picsim.h>
#include <stdint.h>
#include <vector>

struct jumper_lit_t {
    std::vector<int> rows, columns;  // pin numbers; 0 is always high
    std::vector<uint32_t> on;        // counts of steps, row by row
    std::vector<int> mean;           // 0-200, over the last whole window
    uint32_t steps = 0;
    uint64_t ns = 0;
};

void jumper_lit_start(jumper_lit_t* lit, const std::vector<int>& rows, const std::vector<int>& columns);

void jumper_lit_step(jumper_lit_t* lit, const picpin* pins, uint64_t inc_ns);

#endif  // JUMPER_LIT_H
