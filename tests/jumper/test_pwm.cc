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

// Tests the PWM signal maker, using the wave recorder to measure it.
#include <stdio.h>
#include "../../src/lib/jumper_pwm.h"
#include "../../src/lib/jumper_wave.h"

static int failures = 0;

static void check(const char* what, uint64_t got, uint64_t expected) {
    if (got != expected) {
        printf("FAIL %s: got %llu, expected %llu\n", what, (unsigned long long)got, (unsigned long long)expected);
        failures++;
    }
}

static jumper_wave_t run(jumper_pwm_t* pwm, const jumper_timer_regs_t* timer, int channel, int steps) {
    jumper_wave_t wave = {};
    for (int i = 0; i < steps; i++) {
        jumper_wave_step(&wave, jumper_pwm_step(pwm, timer, channel, 1000), 1000);
    }
    return wave;
}

int main() {
    {  // the servo lab: a pulse that isn't a whole percent of the period
        jumper_pwm_t pwm = {};
        const jumper_timer_regs_t timer = {72000000, 71, 19999, {1500, 0, 0, 0}};
        const jumper_wave_t wave = run(&pwm, &timer, 0, 100000);
        check("servo period", wave.period, 20000000);
        check("servo pulse", wave.high, 1500000);
    }
    {  // the same at 8 MHz, on another channel
        jumper_pwm_t pwm = {};
        const jumper_timer_regs_t timer = {8000000, 7, 19999, {0, 0, 0, 1001}};
        check("8 MHz pulse", run(&pwm, &timer, 3, 100000).high, 1001000);
    }
    {  // off and fully on
        jumper_pwm_t pwm = {};
        jumper_timer_regs_t timer = {72000000, 71, 999, {0, 1000, 0, 0}};
        check("0% never changes", run(&pwm, &timer, 0, 5000).edges, 0);
        check("0% is low", jumper_pwm_step(&pwm, &timer, 0, 1000), 0);
        pwm = {};
        check("100% never changes", run(&pwm, &timer, 1, 5000).edges, 0);
        check("100% is high", jumper_pwm_step(&pwm, &timer, 1, 1000), 1);
    }
    {  // a period that isn't a whole number of steps is right on average
        jumper_pwm_t pwm = {};
        const jumper_timer_regs_t timer = {72000000, 0, 755, {378, 0, 0, 0}};  // 10.5 us
        check("2000 periods in 21 ms", run(&pwm, &timer, 0, 21000).edges, 3999);
    }
    {  // a new pulse width waits for the next period
        jumper_pwm_t pwm = {};
        jumper_timer_regs_t timer = {1000000, 0, 99, {50, 0, 0, 0}};
        run(&pwm, &timer, 0, 60);
        timer.ccr[0] = 90;
        check("old width until the period ends", jumper_pwm_step(&pwm, &timer, 0, 1000), 0);
        check("then the new one", run(&pwm, &timer, 0, 1000).high, 90000);
    }
    {  // a timer that isn't set up yet, or stopped
        jumper_pwm_t pwm = {};
        jumper_timer_regs_t timer = {};
        check("no clock is low", run(&pwm, &timer, 0, 100).edges, 0);
        timer = {1000000, 0, 9, {5, 0, 0, 0}};
        check("starts once set up", run(&pwm, &timer, 0, 100).period, 10000);
    }
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
