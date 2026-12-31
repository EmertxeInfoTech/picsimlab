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

// What Jumper's commands need to know of an ATmega328P, which simavr runs. jumper_rc.cc does the rest.
// All of it is called with jumper_parts_lock held: the chip runs only while its thread has that.

#ifndef BSIM_JUMPER_AVR_H
#define BSIM_JUMPER_AVR_H

#include <simavr/sim_avr.h>
#include <stdint.h>

// The chip that runs, or NULL if it is another kind.
extern avr_t* jumper_avr;

// Emulated time in clock cycles. It goes on through a reset.
extern uint64_t jumper_avr_cycles;

// Something may have changed what the inputs read.
extern bool jumper_avr_dirty;

// The program measures the pin that is selected now. Which ones it has measured is forgotten with a reset.
void jumper_avr_measured(void);
void jumper_avr_forget(void);

uint64_t jumper_avr_now(void);  // in ns

// Whether the pin can be an input or output of the program. The crystal and RESET can't.
bool jumper_avr_usable(int pin);

// How a pin is set up: 'u' input pulled up, 'f' floating, 'a' being measured, '-' output.
char jumper_avr_pull(int pin);

// The pin belongs to the chip's I2C, whichever way it points just now.
bool jumper_avr_i2c(int pin);

#endif  // BSIM_JUMPER_AVR_H
