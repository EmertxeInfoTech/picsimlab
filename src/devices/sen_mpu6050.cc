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

void mpu6050_hold(mpu6050_t* mpu, const double degrees[3], uint64_t (*clock)(void)) {
    for (int i = 0; i < 3; i++) {
        mpu->held[i] = degrees[i];
        if (!mpu->clock) {
            mpu->angles[i] = degrees[i];
            mpu->rates[i] = 0;
        }
    }
    if (!mpu->clock) {
        memset(&mpu->regs[ACCEL_XOUT_H], 0, 14);  // it has measured nothing yet
        mpu->clock = clock;
        mpu->moved = clock();
    }
}

// Turns it on to where it is by now.
static void mpu6050_move(mpu6050_t* mpu) {
    const uint64_t now = mpu->clock();
    if (now < mpu->moved) {
        mpu->moved = now;  // the chip has started again
    }
    if (now - mpu->moved > 5000000000ULL) {
        mpu->moved = now - 5000000000ULL;  // by then it has arrived
    }
    for (; now - mpu->moved >= 1000000; mpu->moved += 1000000) {
        for (int i = 0; i < 3; i++) {
            const double left = mpu->held[i] - mpu->angles[i];
            // It starts gently, slows down before the end, and stays below what the smallest range can measure.
            const double wanted = fmax(-200, fmin(200, left * 6));
            mpu->rates[i] += fmax(-2, fmin(2, wanted - mpu->rates[i]));
            if (fabs(left) < 0.01 && fabs(mpu->rates[i]) < 2) {
                mpu->angles[i] = mpu->held[i];
                mpu->rates[i] = 0;
            }
            mpu->angles[i] += mpu->rates[i] / 1000;
        }
    }
}

static void mpu6050_measure(mpu6050_t* mpu) {
    mpu6050_move(mpu);
    if (mpu->regs[PWR_MGMT_1] & 0x40) {
        return;  // asleep
    }
    const double x = mpu->angles[0] * M_PI / 180, y = mpu->angles[1] * M_PI / 180;
    const double* rates = mpu->rates;
    mpu6050_set_accel(mpu, -sin(y), sin(x) * cos(y), cos(x) * cos(y));
    mpu6050_set_gyro(mpu, rates[0] - rates[2] * sin(y), rates[1] * cos(x) + rates[2] * sin(x) * cos(y),
                     rates[2] * cos(x) * cos(y) - rates[1] * sin(x));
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
