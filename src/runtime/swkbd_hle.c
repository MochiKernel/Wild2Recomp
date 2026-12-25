/* nn::swkbd (the Switch keyboard) connected to the PS5 keyboard (sceImeDialog). The game uses it for horse names.

   Layout used by the game (from its code, around 0x80a6fbc4):
       ShowKeyboard(String *out, const ShowKeyboardArg &arg)
       String = { char16_t *buffer; size_t size (bytes) }
       arg + 0x3ac = maximum name length (horse: 9)
   Returns 0 = OK, non-zero = cancel. */
#include "hos.h"
#include <string.h>
#include <unistd.h>

#define MAX_NAME 40

typedef struct {
    int32_t user, type;
    uint64_t languages;
    int32_t enter_label, input_method;
    void *filter;
    uint32_t option, max_length;
    uint16_t *text;
    float x, y;
    int32_t align_x, align_y;
    const uint16_t *placeholder, *title;
    int8_t reserved[16];
} ImeSetting;
_Static_assert(sizeof(ImeSetting) == 96, "layout OrbisImeDialogSetting");

typedef struct {
    int32_t end; /* 0 OK, 1 cancel, 2 abort */
    int8_t reserved[12];
} ImeResult;

int sceSysmoduleLoadModule(uint32_t id);
int sceUserServiceGetInitialUser(int32_t *user);
int sceImeDialogInit(const ImeSetting *setting, const void *extended);
int sceImeDialogGetStatus(void); /* 1 = still open */
int sceImeDialogGetResult(ImeResult *result);
int sceImeDialogTerm(void);

#define SYSMODULE_IME_DIALOG 0x0096

/* KeyboardConfig: clear the part the game fills in next (no more, because it lives on the game's stack) */
HLE(_ZN2nn5swkbd10MakePresetEPNS0_14KeyboardConfigENS0_6PresetE) {
    memset(GP(ARG(0)), 0, 0x3d0);
}

HLE(_ZN2nn5swkbd25GetRequiredWorkBufferSizeEb) { RET(0x1000); }
HLE(_ZN2nn5swkbd27GetRequiredStringBufferSizeEv) { RET(0x7d4); }

/* the keyboard cannot open: give a default name, so the game does not ask again and again */
static const uint16_t fallback[] = u"Kuda";

HLE(_ZN2nn5swkbd12ShowKeyboardEPNS0_6StringERKNS0_15ShowKeyboardArgE) {
    const uint64_t out = G64(ARG(0));
    const uint64_t bytes = G64(ARG(0) + 8);
    if (!out || bytes < 2 * sizeof fallback) {
        RET(1);
        return;
    }
    uint32_t max = G32(ARG(1) + 0x3ac);
    if (!max || max > MAX_NAME) max = MAX_NAME;
    if (max > bytes / 2 - 1) max = (uint32_t)(bytes / 2 - 1);

    static uint16_t text[MAX_NAME + 1];
    memset(text, 0, sizeof text);
    static const uint16_t title[] = u"Name";
    ImeSetting setting = {0};
    sceSysmoduleLoadModule(SYSMODULE_IME_DIALOG);
    sceUserServiceGetInitialUser(&setting.user);
    setting.max_length = max;
    setting.text = text;
    setting.title = title;
    setting.x = 960.0f, setting.y = 540.0f; /* centre of a 1920x1080 screen */
    setting.align_x = 1, setting.align_y = 1;

    const int r = sceImeDialogInit(&setting, NULL);
    hos_log("swkbd: keyboard PS5, max %u chars, init %#x", max, (unsigned)r);
    if (r < 0) {
        memcpy(GP(out), fallback, sizeof fallback);
        RET(0);
        return;
    }
    const int had_core = hos_vcore_away(); /* do not hold the game's core while waiting for someone to type */
    while (sceImeDialogGetStatus() == 1) usleep(16000);
    if (had_core) hos_vcore_back();

    ImeResult result = {0};
    sceImeDialogGetResult(&result);
    sceImeDialogTerm();
    hos_log("swkbd: done, end %d", result.end);
    if (result.end != 0) {
        RET(1);
        return;
    }
    memcpy(GP(out), text, 2 * (max + 1));
    RET(0);
}
