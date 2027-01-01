/* ########################################################################

   PICSimLab - Programmable IC Simulator Laboratory

   ########################################################################

   Copyright (c) : 2010-2026 Luis Claudio Gambôa Lopes <lcgamboa@yahoo.com>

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

   For e-mail suggestions :  lcgamboa@yahoo.com
   ######################################################################## */

#include "bitbang_i2c.h"

typedef struct {
    bitbang_i2c_t bb_i2c;

    unsigned int SIZE;
    unsigned char ADDRB;

    unsigned char* data;
    unsigned short addr;

    unsigned char own_addr;   // on the bus
    unsigned char page[128];  // what this message writes, and where in the page that is
    unsigned char given[128];
    unsigned char any;
    unsigned char protect;  // WP is high
    unsigned char slow;     // it needs time to write, until mi2c_written()
    unsigned char busy;     // and is doing that
} mi2c_t;

void mi2c_init_null(mi2c_t* mem);
void mi2c_rst(mi2c_t* mem);
void mi2c_init(mi2c_t* mem, int sizekbits);
void mi2c_end(mi2c_t* mem);
void mi2c_set_addr(mi2c_t* mem, unsigned char addr);

// Its write time is over.
void mi2c_written(mi2c_t* mem);

unsigned char mi2c_io(mi2c_t* mem, unsigned char scl, unsigned char sda);
