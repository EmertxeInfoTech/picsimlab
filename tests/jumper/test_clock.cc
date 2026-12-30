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

// Tests that the parts keep time with the chip.
#include <stdio.h>
#include "../../src/lib/jumper_clock.h"

static int failures = 0;

static void check(const char* what, int64_t got, int64_t expected) {
    if (got != expected) {
        printf("FAIL %s: got %lld, expected %lld\n", what, (long long)got, (long long)expected);
        failures++;
    }
}

int main() {
    {  // a program that reads a pin every 5.4 us
        int64_t last = 0, run = 0;
        for (int64_t now = 0; now <= 5400000; now += 5400) {
            run += jumper_time_to_run(&last, now, 1000, 22000000, false);
        }
        check("time run while reading a pin 1000 times", run, 5400000);
    }
    {  // and every 0.3 us
        int64_t last = 0, run = 0;
        for (int64_t now = 0; now <= 300000; now += 300) {
            run += jumper_time_to_run(&last, now, 1000, 22000000, false);
        }
        check("time run while reading a pin very fast", run, 300000);
    }
    {  // a keypad: set a row, then read a column at once
        int64_t last = 1000;
        check("a borrowed step", jumper_time_to_run(&last, 1200, 1000, 22000000, true), 1000);
        check("is not run again", jumper_time_to_run(&last, 1900, 1000, 22000000, false), 0);
        check("and time catches up", jumper_time_to_run(&last, 5000, 1000, 22000000, false), 3000);
        check("nothing is borrowed when a step is due", jumper_time_to_run(&last, 6000, 1000, 22000000, true), 1000);
    }
    {  // a program that sets a pin and reads one every 0.7 us, for 100 ms
        int64_t last = 0, run = 0;
        for (int64_t now = 0; now <= 100000000; now += 700) {
            run += jumper_time_to_run(&last, now, 1000, 22000000, true);
        }
        check("parts stay within 20 steps of the chip", run <= 100000000 + 20000, 1);
    }
    {  // a fast keypad scan: every row must reach the parts before its column is read
        int64_t last = 0, run = 0;
        for (int64_t now = 100; now <= 800; now += 100) {
            run += jumper_time_to_run(&last, now, 1000, 22000000, true);
        }
        check("eight rows in a burst", run, 8000);
    }
    {  // a long pause
        int64_t last = 0;
        check("a long pause is cut short", jumper_time_to_run(&last, 900000000, 1000, 22000000, false), 22000000);
        check("and not made up later", jumper_time_to_run(&last, 900001000, 1000, 22000000, false), 1000);
    }
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
