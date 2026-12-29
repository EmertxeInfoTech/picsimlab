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

#include "jumper_pwm.h"

int jumper_pwm_step(jumper_pwm_t* pwm, const jumper_timer_regs_t* timer, int channel, uint64_t inc_ns) {
    if (pwm->phase >= pwm->period) {
        if (!timer->clock_hz) {
            *pwm = jumper_pwm_t();
            return 0;
        }
        const uint64_t tick_num = (timer->psc + 1ULL) * 1000000000ULL;  // a tick is tick_num / clock_hz ns
        const uint64_t ticks = timer->arr + 1ULL;
        const uint64_t high_ticks = timer->ccr[channel] < ticks ? timer->ccr[channel] : ticks;
        pwm->phase -= pwm->period;
        pwm->period = ticks * tick_num / timer->clock_hz;
        pwm->high = high_ticks * tick_num / timer->clock_hz;
        if (!pwm->period) {
            pwm->period = 1;
        }
        pwm->phase %= pwm->period;
    }
    const int level = pwm->phase < pwm->high;
    pwm->phase += inc_ns;
    return level;
}
