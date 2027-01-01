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

#include <stdint.h>

#include <vector>

#include "bitbang_i2c.h"

typedef struct {
    unsigned char regs[0x76];
    unsigned char addr;
    bitbang_i2c_t bb_i2c;
    unsigned int update;
    // Only once mpu6050_hold has been called:
    uint64_t (*clock)(void);  // in ns, or NULL
    uint64_t moved;           // when its angles were worked out
    double angle[4];          // how it is turned, as a quaternion: w, and along X, Y and Z
    double held[4];           // where it is being turned to
    double rates[3];          // round its own X, Y and Z, in degrees/s
    double wanted[3], to[3], going[3], place[3], speed[3];  // of the hand it is in, in mm and mm/s
    int takes;                // for how many ms the hand is still on its way from wanted to to
    bool placed;              // it is known where the hand is
    int falling, shaking;     // for how many ms it has been, or 0
    std::vector<short> movement;  // six for each 10 ms: what pushes it in thousandths of a g, and how the body it is
                                  // fixed to is turned round X, then Y, then Z, in hundredths of a degree
    size_t played;            // for how many ms that has been played
    double push[3];           // what that does to it, in g: to the right, to the back and upwards
} mpu6050_t;

void mpu6050_rst(mpu6050_t* mpu);
void mpu6050_init(mpu6050_t* mpu);
void mpu6050_end(mpu6050_t* mpu);
void mpu6050_set_addr(mpu6050_t* mpu, unsigned char addr);

void mpu6050_set_temp(mpu6050_t* mpu, double temp);                     // degrees
void mpu6050_set_accel(mpu6050_t* mpu, double x, double y, double z);   // g
void mpu6050_set_gyro(mpu6050_t* mpu, double x, double y, double z);    // degrees/s
void mpu6050_set_accel_raw(mpu6050_t* mpu, short x, short y, short z);  // g
void mpu6050_set_gyro_raw(mpu6050_t* mpu, short x, short y, short z);   // degrees/s

// Turns it round X, then Y, then Z, in degrees, about as quickly as a hand does. The first time it is there at once.
// From then on, what it measures comes from how it is held.
void mpu6050_hold(mpu6050_t* mpu, const double degrees[3], uint64_t (*clock)(void));

// The hand that holds it goes there in so many ms: to the right, to the back and upwards, in mm.
void mpu6050_move_to(mpu6050_t* mpu, const double place[3], int ms);
void mpu6050_drop(mpu6050_t* mpu);   // from one metre
void mpu6050_shake(mpu6050_t* mpu);  // for a second

// Plays a movement from its beginning, in the chip's own time, or stops with an empty one. Returns for how many ms it
// has been played by now, or -1 when it is over.
void mpu6050_play(mpu6050_t* mpu, const std::vector<short>& movement);
long mpu6050_played(mpu6050_t* mpu);

unsigned char mpu6050_io_I2C(mpu6050_t* mpu, unsigned char scl, unsigned char sda);

// REGISTERS ADDRESS
#define SELF_TEST_X 0x0D
#define SELF_TEST_Y 0x0E
#define SELF_TEST_Z 0x0F

#define SELF_TEST_A 0x10

#define SMPLRT_DIV 0x19
#define CONFIG 0x1A
#define GYRO_CONFIG 0x1B
#define ACCEL_CONFIG 0x1C

#define FIFO_EN 0x23
#define I2C_MST_CTRL 0x24
//..
#define I2C_MST_STATUS 0x36
#define INT_PIN_CONFIG 0x37
#define INT_ENABLED 0x38

#define INT_STATUS 0x3A
#define ACCEL_XOUT_H 0x3B
#define ACCEL_XOUT_L 0x3C
#define ACCEL_YOUT_H 0x3D
#define ACCEL_YOUT_L 0x3E
#define ACCEL_ZOUT_H 0x3F
#define ACCEL_ZOUT_L 0x40
#define TEMP_OUT_H 0x41
#define TEMP_OUT_L 0x42
#define GYRO_XOUT_H 0x43
#define GYRO_XOUT_L 0x44
#define GYRO_YOUT_H 0x45
#define GYRO_YOUT_L 0x46
#define GYRO_ZOUT_H 0x47
#define GYRO_ZOUT_L 0x48
#define EXT_SENS_DATA_00 0x49
//...
#define EXT_SENS_DATA_23 0x60

#define I2C_SLV0_DO 0x63
#define I2C_SLV0_D1 0x64
#define I2C_SLV0_D2 0x65
#define I2C_SLV0_D3 0x66
#define I2C_MST_DELAY_CTRL 0x67
#define SIGNAL_PATH_RESET 0x68

#define USER_CTRL 0x6A
#define PWR_MGMT_1 0x6B
#define PWR_MGMT_2 0x6C

#define FIFO_COUNT_H 0x72
#define FIFO_COUNT_L 0x73
#define FIFO_R_W 0x74
#define WHO_AM_I 0x75