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

// What several joined chip pins read. No emulator needed, so it can be tested alone.

#ifndef JUMPER_NET_H
#define JUMPER_NET_H

#include <stdint.h>

struct jumper_net_t {
    bool low = false;   // something pulls it hard to ground
    bool high = false;  // something pulls it hard to the supply
    bool up = false;    // a pull-up resistor
    bool down = false;
};

// Adds one pin. drive and pull are as in jumper_inputs.h, and pull is '-' for an output.
// An output with an open drain can only pull down.
void jumper_net_add(jumper_net_t* net, char drive, char pull, bool open_drain, int value);

int jumper_net_level(const jumper_net_t* net, uint64_t ns);

#endif  // JUMPER_NET_H
