/* Cutscene video (Movie/<name>.webm, VP9). The kit has a VP9 decoder (nn_video.c, on libavcodec) for Mario Kart, but BotW on
   Switch 2 calls another SDK version with slightly different names/parameters. This file only adapts them to the kit.

   Switch: video=on in user/wild2recomp.cfg. When off, cutscene videos are skipped (event_hle.c, movie_hle.c). */
#include "hos.h"
#include <string.h>

/* kit functions we call */
void imp__ZN2nn5codec25MakeDecodeImagePreferenceEttNS0_24VideoDecoderOutputFormatENS0_15ImageTilingModeE(Ctx *c);
void imp__ZN2nn5codec26InitializeDecoderImagePoolEPNS0_25VideoDecoderImagePoolTypeEPvmRKNS0_27VideoDecoderImagePreferenceEj(Ctx *c);
void imp__ZN2nn5codec36InitializeVp9DecoderByTransferMemoryEPNS0_14Vp9DecoderTypeEPvmmttjNS0_23VideoDecoderInputFormatENS0_24VideoDecoderOutputFormatENS0_22VideoDecoderOutputModeE(Ctx *c);
void imp__ZN2nn5codec34InitializeVp9DecoderByRemoteMemoryEPNS0_14Vp9DecoderTypeEmttjNS0_23VideoDecoderInputFormatENS0_24VideoDecoderOutputFormatENS0_22VideoDecoderOutputModeE(Ctx *c);
void imp__ZN2nn5codec33GetVp9DecoderSubmissionReadyEventEPNS0_14Vp9DecoderTypeE(Ctx *c);

HLE(_ZN2nn5codec25MakeDecodeImagePreferenceEttNS0_24VideoDecoderOutputFormatENS0_9CodecModeE) {
    imp__ZN2nn5codec25MakeDecodeImagePreferenceEttNS0_24VideoDecoderOutputFormatENS0_15ImageTilingModeE(c);
}

/* the 6th parameter (CodecMode) is not needed */
HLE(_ZN2nn5codec26InitializeDecoderImagePoolEPNS0_25VideoDecoderImagePoolTypeEPvmRKNS0_27VideoDecoderImagePreferenceEjNS0_9CodecModeE) {
    imp__ZN2nn5codec26InitializeDecoderImagePoolEPNS0_25VideoDecoderImagePoolTypeEPvmRKNS0_27VideoDecoderImagePreferenceEj(c);
}

/* (size_t *size, size_t *align, ...): our decoder uses its own memory, so give a small value */
HLE(_ZN2nn5codec29CalculateVp9DecoderWorkBufferEPmS1_mtt) {
    if (ARG(0)) G64(ARG(0)) = 0x100000;
    if (ARG(1)) G64(ARG(1)) = 0x1000;
    RET(0);
}

HLE(_ZN2nn5codec20InitializeVp9DecoderEPNS0_14Vp9DecoderTypeEPvmmttjNS0_23VideoDecoderInputFormatENS0_24VideoDecoderOutputFormatE) {
    hos_log("wild2: video decoder VP9 (transfer memory)");
    imp__ZN2nn5codec36InitializeVp9DecoderByTransferMemoryEPNS0_14Vp9DecoderTypeEPvmmttjNS0_23VideoDecoderInputFormatENS0_24VideoDecoderOutputFormatENS0_22VideoDecoderOutputModeE(c);
}

HLE(_ZN2nn5codec20InitializeVp9DecoderEPNS0_14Vp9DecoderTypeEmttjNS0_23VideoDecoderInputFormatENS0_24VideoDecoderOutputFormatE) {
    hos_log("wild2: video decoder VP9 (memory handle)");
    imp__ZN2nn5codec34InitializeVp9DecoderByRemoteMemoryEPNS0_14Vp9DecoderTypeEmttjNS0_23VideoDecoderInputFormatENS0_24VideoDecoderOutputFormatENS0_22VideoDecoderOutputModeE(c);
}

/* game version: (SystemEventType **out, decoder); kit version: (decoder), returning a pointer */
HLE(_ZN2nn5codec33GetVp9DecoderSubmissionReadyEventEPPNS_2os15SystemEventTypeEPNS0_14Vp9DecoderTypeE) {
    const uint64_t out = ARG(0);
    c->x[0] = ARG(1);
    imp__ZN2nn5codec33GetVp9DecoderSubmissionReadyEventEPNS0_14Vp9DecoderTypeE(c);
    if (out) G64(out) = c->x[0];
    RET(0); /* Result: the library aborts if it is not 0 */
}

/* pictures straight from the GPU: not supported. Logged so we know if the game needs it. */
HLE(_ZN2nn5codec36GetDecoderImagePoolNativeImageHandleEPKNS0_25VideoDecoderImagePoolTypeEj) {
    static int logged;
    if (logged++ < 5) hos_log("wild2: video GetDecoderImagePoolNativeImageHandle(%u) not supported", (unsigned)ARG(1));
    RET(0);
}

HLE(_ZN2nn5codec39EnableUnlimitedResolutionModeForDevelopEv) {}

/* nn::movie: there is no real service. The SDK itself (MediaExtractor::Initialize) calls IsInitialized and aborts if the
   answer is NOT 0, so it is a Result (0 = already initialised), not a bool. */
HLE(_ZN2nn5movie10InitializeEv) {
    hos_log("wild2: nn::movie Initialize");
    RET(0);
}
HLE(_ZN2nn5movie13IsInitializedEv) { RET(0); }
HLE(_ZN2nn5movie8FinalizeEv) { RET(0); }

/* The "decoder accepts data" signal. The kit raises it only when its queue goes from full to not full, but the movie library
   clears it every time it wakes, so the decoder thread can sleep forever. We raise it at Start and before every submit. The
   kit's original functions are renamed to pero_kit_* (scripts/runtime_patch.py). */
void pero_kit_Vp9ReadyEvent(Ctx *c);
void pero_kit_Vp9Start(Ctx *c);
void pero_kit_Vp9Submit(Ctx *c);

static uint64_t ready;
volatile int64_t pero_video_start_ns, pero_video_frame_ns; /* used by audio_hle.c */

void imp__ZN2nn5codec33GetVp9DecoderSubmissionReadyEventEPNS0_14Vp9DecoderTypeE(Ctx *c) {
    pero_kit_Vp9ReadyEvent(c);
    ready = c->x[0];
}

void imp__ZN2nn5codec15StartVp9DecoderEPNS0_14Vp9DecoderTypeE(Ctx *c) {
    pero_kit_Vp9Start(c);
    pero_video_start_ns = pero_video_frame_ns = hos_now_ns();
    hos_log("wild2: video start, signal raised (%#llx)", (unsigned long long)ready);
    if (ready) hos_system_event_signal(ready);
}

/* (u64 *id, decoder, data, size, TimeSpan pts, bool last) */
void imp__ZN2nn5codec27SubmitVp9DecoderInputBufferEPmPNS0_14Vp9DecoderTypeEPKvmNS_8TimeSpanEb(Ctx *c) {
    static unsigned refused;
    const uint64_t size = c->x[3];
    pero_kit_Vp9Submit(c);
    if ((uint32_t)c->x[0]) {
        if (refused++ % 500 == 0) hos_log("wild2: video frame rejected #%u = %#x", refused, (uint32_t)c->x[0]);
        return;
    }
    if (ready && size) hos_system_event_signal(ready);
}

/* (u64 *size, u64 *align, Preference const&, u32 count): "image pool" memory the game allocates in MovieHeap. The kit's
   decoder keeps pictures in its own memory and BotW's library takes them through ReadDecoderOutputImage*, so this memory is
   unused. The kit asks for w*h*4 (8 MB) per picture; 4 pools = 33 MB, which fills MovieHeap, MovieMalloc fails, and the webm
   reader waits for a buffer forever (black video). Ask for one page only; the kit does not copy into a pool that is too small. */
HLE(_ZN2nn5codec31CalculateDecoderImagePoolBufferEPmS1_RKNS0_27VideoDecoderImagePreferenceEj) {
    if (ARG(0)) G64(ARG(0)) = 0x1000ULL * (uint32_t)ARG(3);
    if (ARG(1)) G64(ARG(1)) = 0x1000;
    hos_log("wild2: video image pool %u pictures: asking for only %u KB", (unsigned)ARG(3), 4 * (unsigned)ARG(3));
    RET(0);
}

/* When the game last read a video picture (a sign the video is still playing). */
void pero_kit_ReadNv12(Ctx *c);
void pero_video_sync_log(Ctx *c);   /* audio_hle.c */
void imp__ZN2nn5codec26ReadDecoderOutputImageNv12EPKNS0_25VideoDecoderImagePoolTypeEjttttPvmmS4_mm(Ctx *c) {
    pero_video_frame_ns = hos_now_ns();
    pero_video_sync_log(c);
    pero_kit_ReadNv12(c);
}
