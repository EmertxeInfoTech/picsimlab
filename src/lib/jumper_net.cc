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

#include "jumper_net.h"
#include "jumper_inputs.h"

void jumper_net_add(jumper_net_t* net, char drive, char pull, bool open_drain, int value) {
    net->low |= drive == '0' || (pull == '-' && !value);
    net->high |= drive == '1' || (pull == '-' && value && !open_drain);
    net->up |= pull == 'u';
    net->down |= pull == 'd';
}

int jumper_net_level(const jumper_net_t* net, uint64_t ns) {
    if (net->low || net->high) {
        return !net->low;
    }
    if (net->up || net->down) {
        return net->up;
    }
    return jumper_input_level('f', 'f', ns);
}
