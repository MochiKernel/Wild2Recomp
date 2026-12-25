/* nn::audio functions BotW needs that the kit's runtime (made for Ocarina of Time) does not have.
   lift.sh copies this file to host/; build_game.py compiles it. */
#include "hos.h"
#include <pthread.h>

/* Variants in the kit that can be reused (nn_audio.c). */
void imp__ZN2nn5audio16AcquireVoiceSlotEPNS0_19AudioRendererConfigEPNS0_9VoiceTypeEiiNS0_12SampleFormatEiPKvmPKNS3_15BehaviorOptionsE(Ctx *c);
void imp__ZN2nn5audio29SetVoiceBiquadFilterParameterEPNS0_9VoiceTypeEiRKNS0_21BiquadFilterParameterE(Ctx *c);

/* Play state of each voice (PlayState: Start 0, Stop 1, Pause 2). Without this the stub answers 0 = "playing", and BotW
   updates voices that never started and reads an empty pointer (crash in the audio thread). The key is the guest address
   of the VoiceType; the kit's own Set function is renamed by scripts/runtime_patch.py. */
void pero_kit_SetVoicePlayState(Ctx *c);

#define VOICE_SLOTS 4096
static struct { uint64_t voice; int state; } voice_states[VOICE_SLOTS];
static pthread_mutex_t voice_lock = PTHREAD_MUTEX_INITIALIZER;

static int *voice_state(uint64_t voice) {   /* (with voice_lock held) */
    unsigned i = (unsigned)((voice >> 4) * 2654435761u) % VOICE_SLOTS;
    for (int tries = 0; tries < VOICE_SLOTS; tries++, i = (i + 1) % VOICE_SLOTS) {
        if (!voice_states[i].voice) { voice_states[i].voice = voice; voice_states[i].state = 1; }
        if (voice_states[i].voice == voice) return &voice_states[i].state;
    }
    return NULL;
}

static void voice_state_set(uint64_t voice, int state) {
    pthread_mutex_lock(&voice_lock);
    int *slot = voice_state(voice);
    if (slot) *slot = state;
    pthread_mutex_unlock(&voice_lock);
}

HLE(_ZN2nn5audio17SetVoicePlayStateEPNS0_9VoiceTypeENS1_9PlayStateE) {
    voice_state_set(ARG(0), (int)ARG(1));
    pero_kit_SetVoicePlayState(c);
}
HLE(_ZN2nn5audio17GetVoicePlayStateEPKNS0_9VoiceTypeE) {
    pthread_mutex_lock(&voice_lock);
    const int *slot = voice_state(ARG(0));
    const int state = slot ? *slot : 1;
    pthread_mutex_unlock(&voice_lock);
    RET(state);
}

/* The game stops itself (AbortImpl) if the answer is "no". */
HLE(_ZN2nn5audio29IsValidAudioRendererParameterERKNS0_22AudioRendererParameterE) { RET(1); }

/* Same as the variant with BehaviorOptions; the kit does not read that extra argument. New voices start as Stop. */
HLE(_ZN2nn5audio16AcquireVoiceSlotEPNS0_19AudioRendererConfigEPNS0_9VoiceTypeEiiNS0_12SampleFormatEiPKvm) {
    voice_state_set(ARG(1), 1);
    imp__ZN2nn5audio16AcquireVoiceSlotEPNS0_19AudioRendererConfigEPNS0_9VoiceTypeEiiNS0_12SampleFormatEiPKvmPKNS3_15BehaviorOptionsE(c);
}

/* TBiquadFilterParameter<s16> has the same layout as BiquadFilterParameter. */
HLE(_ZN2nn5audio29SetVoiceBiquadFilterParameterEPNS0_9VoiceTypeEiRKNS0_22TBiquadFilterParameterIsEE) {
    imp__ZN2nn5audio29SetVoiceBiquadFilterParameterEPNS0_9VoiceTypeEiRKNS0_21BiquadFilterParameterE(c);
}

/* The game waits for a state after each request: 1 after attach (loop at 0x8009a3a8), 3 after detach (0x8009a514).
   The kit does not keep the state, so it is kept here; scripts/runtime_patch.py weakens the kit's RequestAttach/Detach so
   the ones below are used. The first word of the object is the pool handle. */
static unsigned char pool_detached[1024];
#define POOL_SLOT (G64(ARG(0)) & 1023)
HLE(_ZN2nn5audio23RequestAttachMemoryPoolEPNS0_14MemoryPoolTypeE) { pool_detached[POOL_SLOT] = 0; RET(1); }
HLE(_ZN2nn5audio23RequestDetachMemoryPoolEPNS0_14MemoryPoolTypeE) { pool_detached[POOL_SLOT] = 1; RET(1); }
HLE(_ZN2nn5audio18GetMemoryPoolStateEPKNS0_14MemoryPoolTypeE) { RET(pool_detached[POOL_SLOT] ? 3 : 1); }
HLE(_ZN2nn5audio16GetAuxSampleRateEPKNS0_7AuxTypeE) { RET(48000); }

/* Circular buffer sink (output recording): not connected, no data is read. */
HLE(_ZN2nn5audio42GetRequiredBufferSizeForCircularBufferSinkEPKNS0_22AudioRendererParameterEiiNS0_12SampleFormatE) { RET(0x10000); }
HLE(_ZN2nn5audio21AddCircularBufferSinkEPNS0_19AudioRendererConfigEPNS0_22CircularBufferSinkTypeEPNS0_12FinalMixTypeEPKaiPvmNS0_12SampleFormatE) { RET(0); }
HLE(_ZN2nn5audio22ReadCircularBufferSinkEPNS0_22CircularBufferSinkTypeEPvm) { RET(0); }

/* BotW video sound: the movie player counts each picture as 1/60 s, but pictures come out at 30 per second (real time).
   So it thinks the picture is behind and pauses the sound every 0.3 s (choppy sound). Stream voices that start within the
   first 5 s of a video are marked, and a "pause" for them becomes "play" while video pictures are still being read. If the
   video is paused or ends, pictures stop being read, so Pause goes through as usual. */
extern volatile int64_t pero_video_start_ns, pero_video_frame_ns;
void pero_kit_AppendWaveBuffer(Ctx *c);
void imp__ZN2nn5audio25GetVoicePlayedSampleCountEPKNS0_9VoiceTypeE(Ctx *c);

#define VIDEO_VOICES 16
static uint64_t video_voices[VIDEO_VOICES];
static int64_t video_voices_of; /* start_ns of the video this list belongs to */
static unsigned video_voice_count;
static pthread_mutex_t video_voice_lock = PTHREAD_MUTEX_INITIALIZER;

static int video_voice_playing(uint64_t voice) {   /* a video voice, and video pictures are still being read */
    if (!pero_video_start_ns || hos_now_ns() - pero_video_frame_ns > 200000000) return 0;
    int found = 0;
    pthread_mutex_lock(&video_voice_lock);
    if (video_voices_of == pero_video_start_ns)
        for (unsigned i = 0; i < video_voice_count; i++) found |= video_voices[i] == voice;
    pthread_mutex_unlock(&video_voice_lock);
    return found;
}

static int video_keeps_playing(uint64_t voice) {
    static unsigned ignored;
    const int found = video_voice_playing(voice);
    if (found && ignored++ < 12)
        hos_log("wild2: sync: game asked for pause %.2f s after Start (ignored)", (hos_now_ns() - pero_video_start_ns) / 1e9);
    return found;
}

/* Together with that pause (0.56 s into the video) the game sets the video music volume to 0 and only raises it after the
   video ends, because it waits for a signal our movie player does not give. That made memory music silent. Volume 0 for a
   video voice is ignored while pictures are still coming; other values go through as usual. */
void pero_kit_SetVoiceVolume(Ctx *c);
HLE(_ZN2nn5audio14SetVoiceVolumeEPNS0_9VoiceTypeEf) {
    float volume;   /* first float argument (s0) */
    memcpy(&volume, &c->vreg[0][0], 4);
    if (volume == 0.0f && video_voice_playing(ARG(0))) {
        static unsigned said;
        if (said++ < 8) hos_log("wild2: sync: volume 0 for a video voice ignored");
        return;
    }
    pero_kit_SetVoiceVolume(c);
}

void imp__ZN2nn5audio16AppendWaveBufferEPNS0_9VoiceTypeEPKNS0_10WaveBufferE(Ctx *c) {
    const uint64_t voice = c->x[0], wb = c->x[1];
    const int64_t start = pero_video_start_ns;
    if (start && hos_now_ns() - start < 5000000000 && wb && hos_guest_range(wb, 32) && !*(const uint8_t *)GP(wb + 0x18) &&
        G32(wb + 0x14) - G32(wb + 0x10) >= 4000) {
        imp__ZN2nn5audio25GetVoicePlayedSampleCountEPKNS0_9VoiceTypeE(c);
        const uint64_t played = c->x[0];
        c->x[0] = voice, c->x[1] = wb;
        if (played < 48000) { /* just started: not BGM that has been playing for a while */
            pthread_mutex_lock(&video_voice_lock);
            if (video_voices_of != start) video_voices_of = start, video_voice_count = 0;
            unsigned i = 0;
            while (i < video_voice_count && video_voices[i] != voice) i++;
            if (i == video_voice_count && i < VIDEO_VOICES) {
                video_voices[video_voice_count++] = voice;
                hos_log("wild2: sync: video voice #%u started %.2f s after Start", i, (hos_now_ns() - start) / 1e9);
            }
            pthread_mutex_unlock(&video_voice_lock);
        }
    }
    if (pero_video_start_ns && hos_now_ns() - pero_video_frame_ns < 200000000) {
        /* temporary: when each new voice (dialogue) starts, relative to the video's Start */
        static uint64_t voices[32];
        static int64_t at[32];
        const int64_t now = hos_now_ns();
        imp__ZN2nn5audio25GetVoicePlayedSampleCountEPKNS0_9VoiceTypeE(c);
        const uint64_t played = c->x[0];
        c->x[0] = voice, c->x[1] = wb;
        if (!played) {
            unsigned i = (unsigned)(voice >> 4) % 32;
            if (voices[i] != voice || now - at[i] > 1000000000)
                hos_log("wild2: sync: new voice %#llx at %.2f s", (unsigned long long)voice, (now - pero_video_start_ns) / 1e9);
            voices[i] = voice, at[i] = now;
        }
    }
    pero_kit_AppendWaveBuffer(c);
}

/* Sync meter (temporary), called each time the game reads a video picture: seconds of sound played (assuming 48 kHz)
   against seconds since the first picture was read. */
void pero_video_sync_log(Ctx *c) {
    static int64_t video, first, last;
    const int64_t now = hos_now_ns();
    if (video != pero_video_start_ns) {
        video = pero_video_start_ns, first = last = now;
        hos_log("wild2: sync: first picture %.2f s after Start", (now - video) / 1e9);
    }
    if (now - last < 5000000000) return;
    last = now;
    pthread_mutex_lock(&video_voice_lock);
    const uint64_t voice = video_voices_of == video && video_voice_count ? video_voices[0] : 0;
    pthread_mutex_unlock(&video_voice_lock);
    if (!voice) { hos_log("wild2: sync: picture %.2f s, video voice not found", (now - first) / 1e9); return; }
    const uint64_t x0 = c->x[0];
    c->x[0] = voice;
    imp__ZN2nn5audio25GetVoicePlayedSampleCountEPKNS0_9VoiceTypeE(c);
    const uint64_t played = c->x[0];
    c->x[0] = x0;
    hos_log("wild2: sync: picture %.2f s, sound %.2f s", (now - first) / 1e9, played / 48000.0);
}

/* Temporary: is the video music file (Sound/Resource/Stream/DemoXXX_SoundTrack.bfstm) opened, and does it succeed? */
void pero_kit_OpenFile(Ctx *c);
void imp__ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci(Ctx *c) {
    char name[160] = "";
    if (hos_guest_range(c->x[1], 1)) snprintf(name, sizeof name, "%s", (const char *)GP(c->x[1]));
    pero_kit_OpenFile(c);
    if (strstr(name, "SoundTrack") || strstr(name, "M_Demo"))
        hos_log("wild2: sync: open %s -> %#x", name, (unsigned)c->x[0]);
}

/* Entry of f_800986b0 (game sound object, intent in x1: 0 play, 1 stop, 2 pause; its VoiceType is at object+0x20),
   inserted by scripts/splice.py. Changed here and not in SetVoicePlayState: while the object believes it is paused the
   game feeds no new buffers, and the sound still breaks up a little. */
void pero_video_sound_state(Ctx *c) {
    if ((int)c->x[1] == 2 && video_keeps_playing(c->x[0] + 0x20)) c->x[1] = 0;
}

