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

#include "jumper_inputs.h"

// The noise may change this often.
static const uint64_t NOISE_NS = 7000000;

int jumper_input_level(char drive, char pull, uint64_t ns) {
    if (drive == '0' || drive == '1') {
        return drive == '1';
    }
    if (pull == 'u') {
        return 1;
    }
    if (drive == 'f' && pull == 'f') {
        // the same time always gives the same level
        return ((ns / NOISE_NS + 1) * 0x9E3779B97F4A7C15ULL) >> 63;
    }
    return 0;
}
