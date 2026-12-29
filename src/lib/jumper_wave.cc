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

#include "jumper_wave.h"

void jumper_wave_step(jumper_wave_t* wave, int level, uint64_t inc_ns) {
    level = level != 0;
    if (wave->started && level != wave->level) {
        wave->edges++;
        if (level) {
            if (wave->rise_seen) {
                wave->period = wave->now - wave->last_rise;
            }
            wave->last_rise = wave->now;
            wave->rise_seen = true;
        } else if (wave->rise_seen) {
            wave->high = wave->now - wave->last_rise;
        }
    }
    wave->started = true;
    wave->level = level;
    wave->now += inc_ns;
}

char jumper_pull(uint32_t cr_nibble, int odr_bit) {
    if (cr_nibble & 3) {
        return '-';
    }
    switch ((cr_nibble >> 2) & 3) {
        case 0:
            return 'a';
        case 2:
            return odr_bit ? 'u' : 'd';
        default:
            return 'f';
    }
}
