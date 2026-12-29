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

// Makes a timer's PWM signal from its registers, exact to the nanosecond on average.
// No emulator needed, so it can be tested alone.

#ifndef JUMPER_PWM_H
#define JUMPER_PWM_H

#include <stdint.h>

// A timer as the emulator reports it.
struct jumper_timer_regs_t {
    uint32_t clock_hz;
    uint32_t psc;
    uint32_t arr;
    uint32_t ccr[4];
};

// Start with all fields zero. Times are in nanoseconds of emulated time.
struct jumper_pwm_t {
    uint64_t phase;
    uint64_t period;
    uint64_t high;
};

// The level for the next inc_ns nanoseconds. As on the chip, new settings take effect at the next period.
int jumper_pwm_step(jumper_pwm_t* pwm, const jumper_timer_regs_t* timer, int channel, uint64_t inc_ns);

#endif  // JUMPER_PWM_H
