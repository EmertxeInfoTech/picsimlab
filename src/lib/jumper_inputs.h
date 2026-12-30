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

// What an input pin reads: the level put on it from outside, or else what its pull resistor makes of it.
// No emulator needed, so it can be tested alone.

#ifndef JUMPER_INPUTS_H
#define JUMPER_INPUTS_H

#include <stdint.h>

// drive: '0' or '1' is a level from outside, 'z' is nothing, and 'f' is a loose wire, which picks up noise.
// pull: as from jumper_pull. ns: emulated time, which only the noise depends on.
int jumper_input_level(char drive, char pull, uint64_t ns);

#endif  // JUMPER_INPUTS_H
