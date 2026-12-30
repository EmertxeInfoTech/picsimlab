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

#include "jumper_lit.h"

// Two rounds of a display that is refreshed 50 times a second.
static const uint64_t WINDOW_NS = 40000000;

void jumper_lit_start(jumper_lit_t* lit, const std::vector<int>& rows, const std::vector<int>& columns) {
    *lit = jumper_lit_t();
    lit->rows = rows;
    lit->columns = columns;
    lit->on.assign(rows.size() * columns.size(), 0);
    lit->mean.assign(lit->on.size(), 0);
}

void jumper_lit_step(jumper_lit_t* lit, const picpin* pins, uint64_t inc_ns) {
    const size_t width = lit->columns.size();
    for (size_t r = 0; r < lit->rows.size(); r++) {
        if (lit->rows[r] && !pins[lit->rows[r] - 1].value) {
            continue;
        }
        for (size_t c = 0; c < width; c++) {
            lit->on[r * width + c] += !lit->columns[c] || pins[lit->columns[c] - 1].value;
        }
    }
    lit->steps++;
    lit->ns += inc_ns;
    if (lit->ns >= WINDOW_NS) {
        for (size_t i = 0; i < lit->on.size(); i++) {
            lit->mean[i] = (lit->on[i] * 200ULL + lit->steps / 2) / lit->steps;
            lit->on[i] = 0;
        }
        lit->steps = 0;
        lit->ns = 0;
    }
}
