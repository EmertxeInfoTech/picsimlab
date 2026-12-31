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

#include "bsim_jumper_avr.h"
#include <stddef.h>

avr_t* jumper_avr = NULL;
uint64_t jumper_avr_cycles = 0;
bool jumper_avr_dirty = true;

// One bit for each analogue pin that the program has measured since the last reset. Which one is selected says little:
// Arduino's own start-up code turns the ADC on with A0 selected, in every sketch.
static uint8_t measured = 0;

// Registers, by their address in RAM.
enum { PINB_ = 0x23, MCUCR_ = 0x55, ADMUX_ = 0x7C, ADCSRA_ = 0x7A, UCSR0B_ = 0xC1, TWCR_ = 0xBC };
enum { RXD = 2, TXD = 3 };

void jumper_avr_measured(void) {
    const int channel = jumper_avr->data[ADMUX_] & 15;
    if (channel < 6) {
        measured |= 1 << channel;
    }
}

void jumper_avr_forget(void) {
    measured = 0;
}

uint64_t jumper_avr_now(void) {
    return (uint64_t)(jumper_avr_cycles * (1e9 / jumper_avr->frequency));
}

// Fills in the port (0 for B, 1 for C, 2 for D) and the bit that a pin of the long package has.
static bool port_and_bit(int pin, int& port, int& bit) {
    if (pin >= 2 && pin <= 6) {
        port = 2;
        bit = pin - 2;
    } else if (pin >= 11 && pin <= 13) {
        port = 2;
        bit = pin - 6;
    } else if (pin >= 14 && pin <= 19) {
        port = 0;
        bit = pin - 14;
    } else if (pin >= 23 && pin <= 28) {
        port = 1;
        bit = pin - 23;
    } else {
        return false;
    }
    return true;
}

bool jumper_avr_usable(int pin) {
    int port, bit;
    return port_and_bit(pin, port, bit);
}

bool jumper_avr_i2c(int pin) {
    return (pin == 27 || pin == 28) && jumper_avr->data[TWCR_] & 1 << 2;
}

char jumper_avr_pull(int pin) {
    int port, bit;
    if (!port_and_bit(pin, port, bit)) {
        return '-';
    }
    const uint8_t* data = jumper_avr->data;
    const bool out = data[PINB_ + port * 3 + 1] >> bit & 1;
    const bool set = data[PINB_ + port * 3 + 2] >> bit & 1;
    // The serial port takes its pins over, whatever they were set up as.
    if (pin == TXD && data[UCSR0B_] & 1 << 3) {
        return '-';
    }
    if (pin == RXD) {
        // The board's USB chip holds this one high through a resistor.
        return out && !(data[UCSR0B_] & 1 << 4) ? '-' : 'u';
    }
    if (out || jumper_avr_i2c(pin)) {
        return '-';
    }
    if (set && !(data[MCUCR_] & 1 << 4)) {
        return 'u';
    }
    return port == 1 && data[ADCSRA_] & 1 << 7 && measured >> bit & 1 ? 'a' : 'f';
}
