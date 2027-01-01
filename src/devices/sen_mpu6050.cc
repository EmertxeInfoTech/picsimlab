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

#include "sen_mpu6050.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define dprintf \
    if (1) {    \
    } else      \
        printf

void mpu6050_set_addr(mpu6050_t* mpu, unsigned char addr) {
    bitbang_i2c_set_addr(&mpu->bb_i2c, addr);
}

void mpu6050_rst(mpu6050_t* mpu) {
    bitbang_i2c_rst(&mpu->bb_i2c);
    mpu->addr = 0;

    mpu->update = 1;

    dprintf("mpu6050 rst\n");
}

void mpu6050_init(mpu6050_t* mpu) {
    dprintf("mpu6050 init\n");

    for (int i = 0; i < 0x76; i++) {
        mpu->regs[i] = 0;
    }

    mpu->regs[PWR_MGMT_1] = 0x40;
    mpu->regs[WHO_AM_I] = 0x68;
    mpu->clock = NULL;

    bitbang_i2c_init(&mpu->bb_i2c, 0x68);
    mpu6050_rst(mpu);
}

void mpu6050_end(mpu6050_t* mpu) {
    dprintf("mpu6050 end\n");
}

// First turned as b, and then as a.
static void turned(const double a[4], const double b[4], double to[4]) {
    const double w = a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3];
    const double x = a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2];
    const double y = a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1];
    const double z = a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0];
    to[0] = w, to[1] = x, to[2] = y, to[3] = z;
}

// Turned round X, then Y, then Z.
static void turned_by(const double degrees[3], double to[4]) {
    to[0] = 1, to[1] = to[2] = to[3] = 0;
    for (int i = 0; i < 3; i++) {
        double axis[4] = {cos(degrees[i] * M_PI / 360), 0, 0, 0};
        axis[i + 1] = sin(degrees[i] * M_PI / 360);
        turned(axis, to, to);
    }
}

void mpu6050_hold(mpu6050_t* mpu, const double degrees[3], uint64_t (*clock)(void)) {
    double held[4];
    turned_by(degrees, held);
    memcpy(mpu->held, held, sizeof(held));
    if (!mpu->clock) {
        memcpy(mpu->angle, held, sizeof(held));
        memset(mpu->rates, 0, sizeof(mpu->rates));
        mpu->placed = false;
        mpu->movement.clear();
        memset(&mpu->regs[ACCEL_XOUT_H], 0, 14);  // it has measured nothing yet
        for (int i = 0; i < 3; i++) {
            mpu->wanted[i] = mpu->to[i] = mpu->going[i] = mpu->place[i] = mpu->speed[i] = mpu->push[i] = 0;
        }
        mpu->takes = mpu->falling = mpu->shaking = 0;
        mpu->clock = clock;
        mpu->moved = clock();
    }
}

void mpu6050_move_to(mpu6050_t* mpu, const double place[3], int ms) {
    for (int i = 0; i < 3; i++) {
        mpu->to[i] = place[i];
        if (!mpu->placed) {
            mpu->wanted[i] = mpu->going[i] = mpu->place[i] = place[i];  // it was there already
        }
    }
    mpu->placed = true;
    mpu->takes = ms > 0 ? ms : 1;
}

void mpu6050_drop(mpu6050_t* mpu) {
    mpu->falling = 1;
    mpu->shaking = 0;
    const double table[3] = {0, 0, 0};
    mpu6050_move_to(mpu, table, 1);  // while it falls, that isn't felt
}

void mpu6050_shake(mpu6050_t* mpu) {
    if (!mpu->falling) {
        mpu->shaking = 1;
    }
}

// Turns it for a millisecond, in one piece and the short way round.
static void mpu6050_turn(mpu6050_t* mpu) {
    const double back[4] = {mpu->angle[0], -mpu->angle[1], -mpu->angle[2], -mpu->angle[3]};
    double left[4];
    turned(back, mpu->held, left);
    const double size = sqrt(left[1] * left[1] + left[2] * left[2] + left[3] * left[3]);
    const double degrees = 2 * atan2(size, fabs(left[0])) * 180 / M_PI, way = left[0] < 0 ? -1 : 1;
    // It starts gently, slows down before the end, and stays below what the smallest range can measure.
    double change[3], most = 0, fastest = 0;
    for (int i = 0; i < 3; i++) {
        change[i] = (size > 1e-12 ? way * left[i + 1] / size : 0) * fmin(200, degrees * 6) - mpu->rates[i];
        most += change[i] * change[i], fastest += mpu->rates[i] * mpu->rates[i];
    }
    if (degrees < 0.01 && fastest < 4) {
        memcpy(mpu->angle, mpu->held, sizeof(mpu->angle));
        memset(mpu->rates, 0, sizeof(mpu->rates));
        return;
    }
    double step[4] = {1, 0, 0, 0};
    for (int i = 0; i < 3; i++) {
        mpu->rates[i] += change[i] * fmin(1, 2 / fmax(sqrt(most), 1e-12));
        step[i + 1] = mpu->rates[i] * M_PI / 360 / 1000;  // small enough to be its own sine
    }
    turned(mpu->angle, step, mpu->angle);
    const double length = sqrt(mpu->angle[0] * mpu->angle[0] + mpu->angle[1] * mpu->angle[1] + mpu->angle[2] * mpu->angle[2] + mpu->angle[3] * mpu->angle[3]);
    for (double& part : mpu->angle) {
        part /= length;
    }
}

// What pushes it in this millisecond, apart from the table under it or the hand that holds it up.
static void mpu6050_push(mpu6050_t* mpu) {
    for (int i = 0; i < 3; i++) {
        // The mouse says where the hand is in steps. An arm makes that smooth, and is there a moment later.
        if (mpu->takes) {
            mpu->wanted[i] += (mpu->to[i] - mpu->wanted[i]) / mpu->takes;
        }
        mpu->going[i] += (mpu->wanted[i] - mpu->going[i]) / 15;
        const double faster = 900 * (mpu->going[i] - mpu->place[i]) - 60 * mpu->speed[i];  // mm/s2
        mpu->speed[i] += faster / 1000;
        mpu->place[i] += mpu->speed[i] / 1000;
        mpu->push[i] = faster / 9810;
    }
    if (mpu->takes) {
        mpu->takes--;
    }
    if (mpu->shaking) {
        const double t = mpu->shaking / 1000.0;
        mpu->push[0] += 1.6 * sin(2 * M_PI * 4 * t);
        if (++mpu->shaking > 1000) {
            mpu->shaking = 0;
        }
    }
    if (mpu->falling) {
        const int falls = 452;  // sqrt(2 * 1 m / g)
        const int after = mpu->falling - falls;
        mpu->push[0] = mpu->push[1] = 0;
        // It hits the table, and jumps a little.
        mpu->push[2] = after < 0 ? -1 : 8 * exp(-after / 30.0) * cos(2 * M_PI * after / 40.0);
        if (++mpu->falling > falls + 250) {
            mpu->falling = 0;
        }
    }
}

static const size_t MOMENT = 10;  // ms from one to the next

// How the body that it is fixed to is turned after so many ms of the movement, and what pushes it.
static void body_at(const mpu6050_t* mpu, size_t ms, double push[3], double turn[4]) {
    const size_t last = mpu->movement.size() / 6 - 1, at = ms / MOMENT < last ? ms / MOMENT : last;
    const short* now = &mpu->movement[at * 6];
    const short* next = &mpu->movement[(at < last ? at + 1 : last) * 6];
    const double share = (ms % MOMENT) / (double)MOMENT;
    double degrees[3];
    for (int i = 0; i < 3; i++) {
        push[i] = (now[i] + (next[i] - now[i]) * share) / 1000;
        degrees[i] = (now[i + 3] + (next[i + 3] - now[i + 3]) * share) / 100;
    }
    turned_by(degrees, turn);
}

// From here on it is how it is without the movement, and is turned back by hand.
static void mpu6050_act_end(mpu6050_t* mpu) {
    double push[3], body[4];
    body_at(mpu, mpu->played, push, body);
    turned(body, mpu->angle, mpu->angle);
    mpu->movement.clear();
}

static void mpu6050_act(mpu6050_t* mpu) {
    if (!mpu->movement.empty() && ++mpu->played > (mpu->movement.size() / 6 - 1) * MOMENT) {
        mpu6050_act_end(mpu);
    }
}

// Works out where it is by now.
static void mpu6050_move(mpu6050_t* mpu) {
    const uint64_t now = mpu->clock();
    if (now < mpu->moved) {
        mpu->moved = now;  // the chip has started again
    }
    if (now - mpu->moved > 5000000000ULL) {
        mpu->moved = now - 5000000000ULL;  // by then it has arrived
    }
    for (; now - mpu->moved >= 1000000; mpu->moved += 1000000) {
        mpu6050_turn(mpu);
        mpu6050_push(mpu);
        mpu6050_act(mpu);
    }
}

void mpu6050_play(mpu6050_t* mpu, const std::vector<short>& movement) {
    mpu6050_move(mpu);
    if (!mpu->movement.empty()) {
        mpu6050_act_end(mpu);
    }
    mpu->movement = movement;
    mpu->played = 0;
}

long mpu6050_played(mpu6050_t* mpu) {
    mpu6050_move(mpu);
    return mpu->movement.empty() ? -1 : (long)mpu->played;
}

static void mpu6050_measure(mpu6050_t* mpu) {
    mpu6050_move(mpu);
    if (mpu->regs[PWR_MGMT_1] & 0x40) {
        return;  // asleep
    }
    // At rest the table pushes it upwards with 1 g. Turned into its own directions:
    double angle[4], rates[3] = {mpu->rates[0], mpu->rates[1], mpu->rates[2]}, push[4] = {0, mpu->push[0], mpu->push[1], mpu->push[2] + 1};
    memcpy(angle, mpu->angle, sizeof(angle));
    if (!mpu->movement.empty()) {
        double more[3], body[4], next[4], soon[3];
        body_at(mpu, mpu->played, more, body);
        body_at(mpu, mpu->played + 1, soon, next);
        // The small turn of the next millisecond, first as the body sees it and then as the sensor does.
        double small[4];
        const double unturned[4] = {body[0], -body[1], -body[2], -body[3]};
        const double out[4] = {mpu->angle[0], -mpu->angle[1], -mpu->angle[2], -mpu->angle[3]};
        turned(unturned, next, small);
        turned(out, small, small);
        turned(small, mpu->angle, small);
        for (int i = 0; i < 3; i++) {
            push[i + 1] += more[i];
            rates[i] += small[i + 1] * (small[0] < 0 ? -1 : 1) * 2 * 1000 * 180 / M_PI;
        }
        turned(body, mpu->angle, angle);
    }
    const double back[4] = {angle[0], -angle[1], -angle[2], -angle[3]};
    turned(back, push, push);
    turned(push, angle, push);
    mpu6050_set_accel(mpu, push[1], push[2], push[3]);
    mpu6050_set_gyro(mpu, rates[0], rates[1], rates[2]);
    mpu6050_set_temp(mpu, 25);
    mpu->regs[INT_STATUS] = 1;  // there is something new
}

unsigned char mpu6050_io_I2C(mpu6050_t* mpu, unsigned char scl, unsigned char sda) {
    unsigned char ret = bitbang_i2c_io(&mpu->bb_i2c, scl, sda);

    switch (bitbang_i2c_get_status(&mpu->bb_i2c)) {
        case I2C_ADDR:
            break;
        case I2C_DATAW:
            if (mpu->bb_i2c.byte == 2) {
                mpu->addr = mpu->bb_i2c.datar;
                dprintf("----> mpu add = %02X\n", mpu->addr);
            }

            if (mpu->bb_i2c.byte > 2) {
                dprintf("write mpu[%04X]=%02X\n", mpu->addr, mpu->bb_i2c.datar);

                const bool measured = mpu->addr >= INT_STATUS && mpu->addr <= EXT_SENS_DATA_23;
                if (mpu->addr < 0x76 && mpu->addr != WHO_AM_I && !measured) {
                    mpu->regs[mpu->addr] = mpu->bb_i2c.datar;
                }

                switch (mpu->addr) {
                    case PWR_MGMT_1:
                        if (mpu->regs[PWR_MGMT_1] & 0x80) {  // everything as at power-on
                            memset(mpu->regs, 0, INT_STATUS);
                            memset(&mpu->regs[I2C_SLV0_DO], 0, WHO_AM_I - I2C_SLV0_DO);
                            if (mpu->clock) {
                                memset(&mpu->regs[ACCEL_XOUT_H], 0, 14);
                            }
                            mpu->regs[PWR_MGMT_1] = 0x40;
                        }
                        break;
                    case SIGNAL_PATH_RESET:
                    case SMPLRT_DIV:
                    case INT_PIN_CONFIG:
                        break;
                    case CONFIG:
                    case GYRO_CONFIG:
                    case ACCEL_CONFIG:
                        mpu->update = 1;
                        break;
                    default:
                        dprintf("mpu write to register 0x%02X not defined yet !!!!!!!!\n", mpu->addr);
                        break;
                }

                mpu->addr++;
                if (mpu->addr == 0x76) {
                    mpu->addr = 0;
                }
            }
            break;
        case I2C_DATAR:
            if (mpu->clock && mpu->bb_i2c.byte == 1) {
                mpu6050_measure(mpu);  // all that is read at once belongs together
            }
            bitbang_i2c_send(&mpu->bb_i2c, mpu->addr < 0x76 ? mpu->regs[mpu->addr] : 0);
            dprintf("mpu6050 read[%04X]=%02X\n", mpu->addr, mpu->regs[mpu->addr]);
            mpu->addr++;
            if (mpu->addr == 0x76) {
                mpu->addr = 0;
            }
            break;
    }

    return ret;
}

void mpu6050_set_temp(mpu6050_t* mpu, double temp) {
    // Temperature in degrees C = (TEMP_OUT Register Value as a signed quantity)/340 + 36.53

    short itemp = (temp - 36.53) * 340;

    mpu->regs[TEMP_OUT_H] = (itemp & 0xFF00) >> 8;
    mpu->regs[TEMP_OUT_L] = itemp & 0x00FF;
}

void mpu6050_set_accel(mpu6050_t* mpu, double x, double y, double z) {
    double sens;

    switch ((mpu->regs[ACCEL_CONFIG] & 0x18) >> 3) {
        case 0:  // 2g
        default:
            sens = 16384;
            break;
        case 1:  // 4g
            sens = 8192;
            break;
        case 2:  // 8g
            sens = 4096;
            break;
        case 3:  // 16g
            sens = 2048;
            break;
    }

    short ix = fmax(-32768, fmin(32767, round(x * sens)));
    short iy = fmax(-32768, fmin(32767, round(y * sens)));
    short iz = fmax(-32768, fmin(32767, round(z * sens)));

    mpu->regs[ACCEL_XOUT_H] = (ix & 0xFF00) >> 8;
    mpu->regs[ACCEL_XOUT_L] = ix & 0x00FF;
    mpu->regs[ACCEL_YOUT_H] = (iy & 0xFF00) >> 8;
    mpu->regs[ACCEL_YOUT_L] = iy & 0x00FF;
    mpu->regs[ACCEL_ZOUT_H] = (iz & 0xFF00) >> 8;
    mpu->regs[ACCEL_ZOUT_L] = iz & 0x00FF;
}

void mpu6050_set_gyro(mpu6050_t* mpu, double x, double y, double z) {
    double sens;

    switch ((mpu->regs[GYRO_CONFIG] & 0x18) >> 3) {
        case 0:  // 250g/s
        default:
            sens = 131;
            break;
        case 1:  // 500g/s
            sens = 65.5;
            break;
        case 2:  // 1000g/s
            sens = 32.8;
            break;
        case 3:  // 2000g/s
            sens = 16.4;
            break;
    }

    short ix = fmax(-32768, fmin(32767, round(x * sens)));
    short iy = fmax(-32768, fmin(32767, round(y * sens)));
    short iz = fmax(-32768, fmin(32767, round(z * sens)));

    mpu->regs[GYRO_XOUT_H] = (ix & 0xFF00) >> 8;
    mpu->regs[GYRO_XOUT_L] = ix & 0x00FF;
    mpu->regs[GYRO_YOUT_H] = (iy & 0xFF00) >> 8;
    mpu->regs[GYRO_YOUT_L] = iy & 0x00FF;
    mpu->regs[GYRO_ZOUT_H] = (iz & 0xFF00) >> 8;
    mpu->regs[GYRO_ZOUT_L] = iz & 0x00FF;
}

void mpu6050_set_accel_raw(mpu6050_t* mpu, short x, short y, short z) {
    mpu->regs[ACCEL_XOUT_H] = (x & 0xFF00) >> 8;
    mpu->regs[ACCEL_XOUT_L] = x & 0x00FF;
    mpu->regs[ACCEL_YOUT_H] = (y & 0xFF00) >> 8;
    mpu->regs[ACCEL_YOUT_L] = y & 0x00FF;
    mpu->regs[ACCEL_ZOUT_H] = (z & 0xFF00) >> 8;
    mpu->regs[ACCEL_ZOUT_L] = z & 0x00FF;
}

void mpu6050_set_gyro_raw(mpu6050_t* mpu, short x, short y, short z) {
    mpu->regs[GYRO_XOUT_H] = (x & 0xFF00) >> 8;
    mpu->regs[GYRO_XOUT_L] = x & 0x00FF;
    mpu->regs[GYRO_YOUT_H] = (y & 0xFF00) >> 8;
    mpu->regs[GYRO_YOUT_L] = y & 0x00FF;
    mpu->regs[GYRO_ZOUT_H] = (z & 0xFF00) >> 8;
    mpu->regs[GYRO_ZOUT_L] = z & 0x00FF;
}
