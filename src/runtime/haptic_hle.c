/* DualSense haptics: the left/right actuators get a 48 kHz audio signal through the PS5 vibration port.
   Two sources are mixed: (1) impacts in the game's audio (low-passed, dropping sustained sounds such as music),
   (2) vibration sent by the game itself (in haptic mode the normal motors are silent, so we imitate them here).
   If the port cannot be opened, normal motor rumble keeps working as before.
   How to open the port follows PS5 homebrew projects (mcla-recomp, PS5_RetroArch), not official Sony documentation. */
#include "hos.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <unistd.h>

/* ---- tune here ---- */
#define CUTOFF_HZ 120.0f   /* low-pass: voices and high notes are dropped */
#define THRESHOLD 0.03f    /* impacts quieter than this are ignored */
#define ATTACK_MS 1.0f
#define RELEASE_MS 80.0f
#define BACKGROUND_MS 400.0f /* slow average = background sound; only what is louder than this passes */
#define AUDIO_GAIN 2.5f
#define RUMBLE_GAIN 0.9f   /* game vibration */
#define BOW_HUM 0.18f      /* hum of the bowstring while R2 is held (right side only) */
#define BOW_KICK 0.9f      /* kick when the arrow is released */
#define HIT_KICK 1.7f      /* the weapon hit something (its life dropped): tree, rock, enemy */
#define BEAT 0.5f          /* heartbeat when stamina is almost gone */

int sceAudioOutInit(void);
int sceAudioOutOpen(int user, int type, int index, uint32_t grain, uint32_t rate, uint32_t format);
int sceAudioOutOutput(int port, const void *samples);
int sceAudioOutClose(int port);
int sceUserServiceGetInitialUser(int32_t *user);
int scePadGetHandle(int32_t user, int32_t type, int32_t index);
int scePadSetVibrationMode(int32_t handle, int32_t mode);
int16_t hos_sdl_pad_axis(void *pad, int axis); /* 5 = R2, 0..32767; 0 while our menu is open */

enum { PORT_VIBRATION = 10, GRAIN = 256, RATE = 48000, S16_STEREO = 1, F32_STEREO = 4, MODE_HAPTIC = 1, MODE_MOTOR = 2 };
#define RING 4096 /* stereo frames, must be a power of two */

static float ring[RING * 2];
static atomic_uint ring_write, ring_read;
static atomic_uint rumble_low, rumble_high; /* 0..65535 */
static atomic_int active;
static atomic_int hit_pending, draining;
static atomic_uint stamina_left = 1000; /* 0..1000 of the last wheel */
static int port = -1, is_float;
static int32_t pad = -1;

/* ---- game audio tap: called from the audio callback, no allocation ---- */
typedef void (*Pull)(void *user, uint8_t *out, int len);
static Pull game_pull;
static int game_s16;

static void listen(const uint8_t *pcm, int frames) {
    static float b0, b1, b2, a1, a2, attack, release, background;
    static struct {
        float x1, x2, y1, y2, fast, slow;
    } ch[2];
    if (!b0) {
        const float w = 6.2831853f * CUTOFF_HZ / RATE, alpha = sinf(w) / 1.4142136f, c = cosf(w), a0 = 1 + alpha;
        b0 = (1 - c) / 2 / a0, b1 = (1 - c) / a0, b2 = b0, a1 = -2 * c / a0, a2 = (1 - alpha) / a0;
        attack = expf(-1000.0f / (RATE * ATTACK_MS)), release = expf(-1000.0f / (RATE * RELEASE_MS));
        background = expf(-1000.0f / (RATE * BACKGROUND_MS));
    }
    unsigned at = atomic_load_explicit(&ring_write, memory_order_relaxed);
    for (int i = 0; i < frames; i++, at++) {
        for (int k = 0; k < 2; k++) {
            const float in = game_s16 ? ((const int16_t *)pcm)[i * 2 + k] / 32768.0f : ((const float *)pcm)[i * 2 + k];
            const float out = b0 * in + b1 * ch[k].x1 + b2 * ch[k].x2 - a1 * ch[k].y1 - a2 * ch[k].y2 + 1e-18f;
            ch[k].x2 = ch[k].x1, ch[k].x1 = in, ch[k].y2 = ch[k].y1, ch[k].y1 = out;
            const float level = fabsf(out), coef = level > ch[k].fast ? attack : release;
            ch[k].fast = level + (ch[k].fast - level) * coef;
            ch[k].slow = ch[k].fast + (ch[k].slow - ch[k].fast) * background;
            float gate = (ch[k].fast - ch[k].slow * 1.1f - THRESHOLD) / (ch[k].fast + 1e-6f);
            gate = gate < 0 ? 0 : gate > 1 ? 1 : gate;
            ring[(at & (RING - 1)) * 2 + k] = out * gate * AUDIO_GAIN;
        }
    }
    atomic_store_explicit(&ring_write, at, memory_order_release);
}

static void tap(void *user, uint8_t *out, int len) {
    game_pull(user, out, len);
    if (atomic_load_explicit(&active, memory_order_relaxed)) listen(out, len / (game_s16 ? 4 : 8));
}

/* replaces the kit function (original = pero_kit_audio_open, see scripts/runtime_patch.py) */
int pero_kit_audio_open(int freq, int channels, int s16, Pull pull, void *user);
int hos_sdl_audio_open(int freq, int channels, int s16, Pull pull, void *user) {
    if (channels != 2) return pero_kit_audio_open(freq, channels, s16, pull, user);
    game_pull = pull, game_s16 = s16;
    return pero_kit_audio_open(freq, channels, s16, tap, user);
}

/* config_hle.c: game hook */
void pero_haptic_hit(void) { atomic_store(&hit_pending, 1); }

void pero_haptic_stamina(float now, float max) { /* called whenever stamina changes: drained or recovered */
    static unsigned calls, logged;
    if (!(max > 0.0f && max < 100000.0f && now > -100000.0f && now <= max + 1.0f)) return;
    const float low = max > 1500.0f ? 1000.0f : max * 0.3f; /* one wheel = 1000 */
    const float left = now > 0.0f ? now / low : 0.0f;
    if (left < 1.0f) { /* below one wheel: beats while draining and while recovering */
        atomic_store(&stamina_left, (unsigned)(left * 1000.0f));
        atomic_store(&draining, 40); /* ~0.2 s */
    }
    if (calls++ % 30 == 0 && logged < 200) logged++, hos_log("wild2: stamina %.0f / %.0f", now, max);
}

/* ---- haptic thread ---- */
static void *haptic_thread(void *unused) {
    (void)unused;
    static int16_t out_s16[GRAIN * 2] __attribute__((aligned(64)));
    static float out_f32[GRAIN * 2] __attribute__((aligned(64)));
    float low = 0, high = 0, phase_low = 0, phase_high = 0;
    int failed = 0;
    float held = 0, hum = 0, kick = 0, phase_bow = 0, phase_kick = 0;
    int full = 0;
    float hit = 0, phase_hit = 0, beat = 0, phase_beat = 0, beat_time = 0;
    for (;;) {
        unsigned at = atomic_load_explicit(&ring_read, memory_order_relaxed);
        const unsigned end = atomic_load_explicit(&ring_write, memory_order_acquire);
        if (end - at > 3 * GRAIN) at = end - GRAIN; /* do not fall behind */
        const float want_low = atomic_load(&rumble_low) / 65535.0f, want_high = atomic_load(&rumble_high) / 65535.0f;
        /* bow: tension grows while R2 is held, one kick on release */
        const float r2 = hos_sdl_pad_axis(NULL, 5) / 32767.0f;
        if (r2 > 0.15f) {
            held += (float)GRAIN / RATE;
            if (r2 > 0.5f) full = 1;
        } else {
            if (full && held > 0.15f) kick = BOW_KICK, phase_kick = 0;
            held = 0, full = 0;
        }
        const float tension = held > 0.8f ? 1.0f : held / 0.8f;
        const float want_hum = r2 > 0.15f ? BOW_HUM * r2 * (0.3f + 0.7f * tension) : 0.0f;
        const float bow_hz = 80.0f + 70.0f * tension;
        if (atomic_exchange(&hit_pending, 0)) hit = HIT_KICK, phase_hit = 0;
        /* lub-dub: the less stamina, the faster */
        const int drain = atomic_load(&draining);
        if (drain > 0) atomic_store(&draining, drain - 1);
        const float left = atomic_load(&stamina_left) / 1000.0f;
        float want_beat = 0.0f;
        if (drain > 0) {
            beat_time += (float)GRAIN / RATE;
            if (beat_time >= 0.4f + 0.5f * left) beat_time = 0;
            if (beat_time < 0.06f || (beat_time > 0.15f && beat_time < 0.2f)) want_beat = BEAT;
        } else beat_time = 0;
        for (int i = 0; i < GRAIN; i++) {
            float l = 0, r = 0;
            if (at != end) l = ring[(at & (RING - 1)) * 2], r = ring[(at & (RING - 1)) * 2 + 1], at++;
            low += (want_low - low) * 0.02f, high += (want_high - high) * 0.02f; /* smooth, no clicks */
            phase_low += 60.0f / RATE, phase_high += 170.0f / RATE;
            phase_low -= (int)phase_low, phase_high -= (int)phase_high;
            const float game = (low * sinf(phase_low * 6.2831853f) + 0.6f * high * sinf(phase_high * 6.2831853f)) * RUMBLE_GAIN;
            hum += (want_hum - hum) * 0.01f, kick *= 0.9983f; /* the kick fades in ~50 ms */
            phase_bow += bow_hz / RATE, phase_kick += 90.0f / RATE;
            phase_bow -= (int)phase_bow, phase_kick -= (int)phase_kick;
            const float bow = hum * sinf(phase_bow * 6.2831853f) + (kick > 0.01f ? kick * sinf(phase_kick * 6.2831853f) : 0.0f);
            hit *= 0.9992f; /* fades in ~120 ms */
            beat += (want_beat - beat) * 0.02f;
            phase_hit += 90.0f / RATE, phase_beat += 55.0f / RATE;
            phase_hit -= (int)phase_hit, phase_beat -= (int)phase_beat;
            const float thud = hit > 0.01f ? hit * sinf(phase_hit * 6.2831853f) : 0.0f;
            const float heart = beat * sinf(phase_beat * 6.2831853f);
            /* hits: strong on the right (weapon), a little on the left; soft limit -1..1 */
            l = tanhf(l + game + 0.35f * thud + heart), r = tanhf(r + game + bow + thud + heart);
            out_f32[i * 2] = l, out_f32[i * 2 + 1] = r;
            out_s16[i * 2] = (int16_t)(l * 32767.0f), out_s16[i * 2 + 1] = (int16_t)(r * 32767.0f);
        }
        atomic_store_explicit(&ring_read, at, memory_order_release);
        if (sceAudioOutOutput(port, is_float ? (const void *)out_f32 : (const void *)out_s16) < 0) {
            if (++failed >= 40) break;
            usleep(2000);
        } else failed = 0;
    }
    hos_log("wild2: haptics stopped (output failed), back to normal motors");
    atomic_store(&active, 0);
    scePadSetVibrationMode(pad, MODE_MOTOR);
    sceAudioOutClose(port);
    return NULL;
}

/* called once a second by the config thread */
void pero_haptic_tick(void) {
    static int tried, ticks;
    if (atomic_load(&active)) {
        if (++ticks % 5 == 0) scePadSetVibrationMode(pad, MODE_HAPTIC); /* reconnecting a controller puts it back in motor mode */
        return;
    }
    if (tried) return;
    int32_t user = -1;
    if (sceUserServiceGetInitialUser(&user)) return;
    pad = scePadGetHandle(user, 0, 0);
    if (pad < 0) return;
    tried = 1;
    sceAudioOutInit();
    port = sceAudioOutOpen(user, PORT_VIBRATION, 0, GRAIN, RATE, S16_STEREO);
    if (port < 0) is_float = 1, port = sceAudioOutOpen(user, PORT_VIBRATION, 0, GRAIN, RATE, F32_STEREO);
    if (port < 0) {
        hos_log("wild2: no haptics, port failed (%#x); keeping normal motors", (unsigned)port);
        return;
    }
    const int mode = scePadSetVibrationMode(pad, MODE_HAPTIC);
    pthread_t thread;
    if (mode || pthread_create(&thread, NULL, haptic_thread, NULL)) {
        hos_log("wild2: no haptics, mode/thread failed (%#x); keeping normal motors", (unsigned)mode);
        scePadSetVibrationMode(pad, MODE_MOTOR);
        sceAudioOutClose(port);
        return;
    }
    pthread_detach(thread);
    atomic_store(&active, 1);
    hos_log("wild2: haptics on (port %d, %s)", port, is_float ? "float" : "16-bit");
}

/* rumble_hle.c: 1 = haptics handle vibration, the motors need not be called */
int pero_haptic_rumble(uint16_t low, uint16_t high) {
    atomic_store(&rumble_low, low);
    atomic_store(&rumble_high, high);
    return atomic_load(&active);
}
