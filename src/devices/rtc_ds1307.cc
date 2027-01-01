/* ########################################################################

   PICSimLab - Programmable IC Simulator Laboratory

   ########################################################################

   Copyright (c) : 2010-2026  Luis Claudio Gambôa Lopes <lcgamboa@yahoo.com>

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

#include "rtc_ds1307.h"
#include "../lib/board.h"

#include <string.h>

enum { DS_SECONDS = 0, DS_MINUTES, DS_HOURS, DS_DAY, DS_DATE, DS_MONTH, DS_YEAR, DS_CTRL };
enum { CH = 0x80, H12 = 0x40, PM = 0x20, OUT = 0x80, SQWE = 0x10 };

// The bits that each register has.
static const unsigned char bits[8] = {0xFF, 0x7F, 0x7F, 0x07, 0x3F, 0x1F, 0xFF, 0x93};

static int number(unsigned char bcd) { return (bcd >> 4) * 10 + (bcd & 0x0F); }
static unsigned char bcd(int number) { return (number / 10) << 4 | number % 10; }

static int get_hour(const rtc_ds1307_t* rtc) {
    const unsigned char hours = rtc->data[DS_HOURS];
    return hours & H12 ? number(hours & 0x1F) % 12 + (hours & PM ? 12 : 0) : number(hours);
}

static void set_hour(rtc_ds1307_t* rtc, int hour) {
    unsigned char& hours = rtc->data[DS_HOURS];
    hours = hours & H12 ? H12 | (hour >= 12 ? PM : 0) | bcd((hour + 11) % 12 + 1) : bcd(hour);
}

// A second later. It counts by itself, so that no time zone and no summer time matters, and the weekday stays the program's.
static void second(rtc_ds1307_t* rtc) {
    static const unsigned char days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    unsigned char* data = rtc->data;
    const auto next = [&](int i, int end) {  // true if it begins again
        const int now = number(data[i]) + 1;
        data[i] = now >= end ? 0 : bcd(now);
        return now >= end;
    };
    if (!next(DS_SECONDS, 60) || !next(DS_MINUTES, 60)) {
        return;
    }
    const int hour = get_hour(rtc) + 1;
    set_hour(rtc, hour % 24);
    if (hour < 24) {
        return;
    }
    data[DS_DAY] = data[DS_DAY] % 7 + 1;
    const int month = number(data[DS_MONTH]), year = number(data[DS_YEAR]);
    const int last = month < 1 || month > 12 ? 31 : days[month - 1] + (month == 2 && year % 4 == 0);
    if (!next(DS_DATE, last + 1)) {
        return;
    }
    data[DS_DATE] = 1;
    if (next(DS_MONTH, 13)) {
        data[DS_MONTH] = 1;
        next(DS_YEAR, 100);
    }
}

static void put_sq(rtc_ds1307_t* rtc) {
    const unsigned char control = rtc->data[DS_CTRL];
    // TODO the faster square waves: they show as 1 Hz
    const unsigned char sq = control & SQWE ? rtc->late : (control & OUT) != 0;
    if (sq != rtc->sq) {
        rtc->sq = sq;
        ioupdated = 1;
    }
}

static void begin_second(rtc_ds1307_t* rtc) {
    rtc->late = 0;
    if (rtc->pboard) {
        rtc->pboard->TimerSetState(rtc->TimerID, 1);
    }
}

void rtc_ds1307_half_second(rtc_ds1307_t* rtc) {
    if (rtc->data[DS_SECONDS] & CH) {
        return;
    }
    rtc->late = !rtc->late;
    if (!rtc->late) {
        second(rtc);
    }
    put_sq(rtc);
}

static void rtc_ds1307_callback(void* arg) { rtc_ds1307_half_second((rtc_ds1307_t*)arg); }

// The board's reset doesn't reach the clock.
void rtc_ds1307_rst(rtc_ds1307_t* rtc) { bitbang_i2c_rst(&rtc->bb_i2c); }

void rtc_ds1307_init(rtc_ds1307_t* rtc, board* pboard_) {
    memset(rtc, 0, sizeof(*rtc));
    bitbang_i2c_init(&rtc->bb_i2c, 0x68);
    if (pboard_) {
        rtc->TimerID = pboard_->TimerRegister_ms(500, rtc_ds1307_callback, rtc);
        rtc->pboard = pboard_;
    }
    rtc_ds1307_setUtime(rtc, time(NULL));
}

void rtc_ds1307_end(rtc_ds1307_t* rtc) {
    if (rtc->pboard) {
        rtc->pboard->TimerUnregister(rtc->TimerID);
    }
}

void rtc_ds1307_setUtime(rtc_ds1307_t* rtc, time_t utime) {
    struct tm now;
#ifdef _WIN_
    localtime_s(&now, &utime);
#else
    localtime_r(&utime, &now);
#endif
    rtc->data[DS_SECONDS] = bcd(now.tm_sec % 60);
    rtc->data[DS_MINUTES] = bcd(now.tm_min);
    set_hour(rtc, now.tm_hour);
    rtc->data[DS_DAY] = now.tm_wday ? now.tm_wday : 7;
    rtc->data[DS_DATE] = bcd(now.tm_mday);
    rtc->data[DS_MONTH] = bcd(now.tm_mon + 1);
    rtc->data[DS_YEAR] = bcd(now.tm_year % 100);
    begin_second(rtc);
    put_sq(rtc);
}

void rtc_ds1307_restore(rtc_ds1307_t* rtc, const unsigned char data[64], unsigned long seconds) {
    memcpy(rtc->data, data, 64);
    for (int i = 0; i < 8; i++) {
        rtc->data[i] &= bits[i];
    }
    if (!(rtc->data[DS_SECONDS] & CH)) {
        while (seconds--) {
            second(rtc);
        }
    }
    begin_second(rtc);
    put_sq(rtc);
}

unsigned char rtc_ds1307_I2C_io(rtc_ds1307_t* rtc, unsigned char scl, unsigned char sda) {
    const unsigned char ret = bitbang_i2c_io(&rtc->bb_i2c, scl, sda);

    switch (bitbang_i2c_get_status(&rtc->bb_i2c)) {
        case I2C_START:
            memcpy(rtc->read, rtc->data, sizeof(rtc->read));
            break;
        case I2C_DATAW:
            if (rtc->bb_i2c.byte == 2) {
                rtc->addr = rtc->bb_i2c.datar % 64;
                break;
            }
            rtc->data[rtc->addr] = rtc->bb_i2c.datar & (rtc->addr < 8 ? bits[rtc->addr] : 0xFF);
            if (rtc->addr == DS_SECONDS) {
                begin_second(rtc);
            }
            if (rtc->addr == DS_SECONDS || rtc->addr == DS_CTRL) {
                put_sq(rtc);
            }
            rtc->addr = (rtc->addr + 1) % 64;
            break;
        case I2C_DATAR:
            bitbang_i2c_send(&rtc->bb_i2c, rtc->addr < sizeof(rtc->read) ? rtc->read[rtc->addr] : rtc->data[rtc->addr]);
            rtc->addr = (rtc->addr + 1) % 64;
            if (rtc->addr == 0) {
                memcpy(rtc->read, rtc->data, sizeof(rtc->read));
            }
            break;
    }

    return ret;
}
