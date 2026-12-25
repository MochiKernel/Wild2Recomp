/* DualSense gyro.

   The kit already has all the motion logic: host/pad_sdl.c reads the sensor, host/hos_motion.h filters it (drift,
   orientation) and nn::hid::GetSixAxisSensorStates hands it to the game. Only three functions in host/ps5/hos_sdl_ps5.c
   are empty (they always answer "no sensor"). scripts/runtime_patch.py weakens those symbols, so the definitions here win.

   pad_sdl.c expects SDL units: accelerometer m/s^2, gyroscope rad/s. libScePad gives the accelerometer in G and the gyro
   in rad/s, with the same axes as SDL (x right, y up, z towards the player), so only the accelerometer is multiplied by gravity. */
#include "hos.h"

int scePadGetHandle(int32_t user_id, int32_t port_type, int32_t index);
int scePadReadState(int32_t handle, void *data);
int scePadSetMotionSensorState(int32_t handle, int enable);
int sceUserServiceGetInitialUser(int32_t *user_id);

/* ScePadData: 120 bytes. We only read acceleration (0x1c), angular velocity (0x28) and connected (0x4c). */
#define PAD_DATA_SIZE 120
#define PAD_ACCEL 0x1c
#define PAD_GYRO 0x28
#define PAD_CONNECTED 0x4c
#define GRAVITY 9.80665f

/* handle of player 0; the kit's pad_poll opens the pad, we just borrow it */
static int pad_handle(void) {
    int32_t user;
    return sceUserServiceGetInitialUser(&user) < 0 ? -1 : scePadGetHandle(user, 0, 0);
}

int hos_sdl_pad_has_sensor(void *pad, int type) {
    (void)pad, (void)type;
    return pad_handle() >= 0;
}

int hos_sdl_pad_sensor_enable(void *pad, int type, int on) {
    (void)pad, (void)type;
    const int handle = pad_handle();
    return handle >= 0 && scePadSetMotionSensorState(handle, on != 0) == 0;
}

int hos_sdl_pad_sensor(void *pad, int type, float *data, int n) {
    (void)pad;
    const int handle = pad_handle();
    uint8_t state[PAD_DATA_SIZE];
    int32_t connected;
    if (handle < 0 || n < 3 || scePadReadState(handle, state) != 0) return 0;
    memcpy(&connected, state + PAD_CONNECTED, sizeof connected);
    if (!connected) return 0;
    const int accel = type == 1; /* HOS_SDL_SENSOR_ACCEL = 1, GYRO = 2 */
    memcpy(data, state + (accel ? PAD_ACCEL : PAD_GYRO), 3 * sizeof(float));
    if (accel)
        for (int i = 0; i < 3; i++) data[i] *= GRAVITY;
    return 1;
}
