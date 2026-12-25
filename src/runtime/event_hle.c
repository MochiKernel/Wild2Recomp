/* Event flow hook for cutscene videos.

   Hook in the game's evfl interpreter (f_800d1060, after 0x800d1118), installed by scripts/splice.py:
   x8 = flowchart, x27 = current event, x17 = the node's state byte (2 = ready, 3 = waiting, 4 = done).

   Two jobs:
   1. Skip the Demo_CallDemo step that plays a video (Movie/<name>.webm). When a video demo starts without the video, the
      camera and the warp after it get stuck. Setting state = 4 means the demo never starts.
   2. Log events (temporary), so the last step before a hang can be matched with the .bfevfl. */
#include "hos.h"
#include <stdio.h>

/* hos_guest_range accepts pointer 0, but many evfl fields really are empty (for example a subflow without parameters) */
static int readable(uint64_t address, size_t n) {
    return address && hos_guest_range(address, n);
}

/* evfl string: 16-bit length, then the characters */
static const char *name_at(uint64_t address, char *out, size_t cap) {
    snprintf(out, cap, "?");
    if (!readable(address, 2)) return out;
    uint16_t n;
    memcpy(&n, GP(address), 2);
    if (n >= cap) n = (uint16_t)(cap - 1);
    if (!hos_guest_range(address + 2, n)) return out;
    memcpy(out, GP(address + 2), n);
    out[n] = 0;
    return out;
}

/* actor and action/query name for event type 0 (action) or 1 (switch) */
static int actor_names(uint64_t chart, uint64_t event, unsigned type, char actor[64], char action[64]) {
    const uint16_t *at = (const uint16_t *)GP(event + 0xc);
    const uint64_t records = G64(chart + 0x28), record = records + 0x38ull * at[0];
    if (!records || !readable(record, 0x38)) return 0;
    const uint64_t names = G64(record + (type == 0 ? 0x18 : 0x20)), list = names + 8ull * at[1];
    name_at(G64(record), actor, 64);
    name_at(names && readable(list, 8) ? G64(list) : 0, action, 64);
    return 1;
}

/* string parameter `key` of an action event, or "" */
static const char *string_param(uint64_t event, const char *key, char *out, size_t cap) {
    out[0] = 0;
    const uint64_t params = G64(event + 0x10);
    if (!readable(params, 0x10)) return out;
    const unsigned count = *(const uint16_t *)GP(params + 2);
    const uint64_t dict = G64(params + 8);
    if (count > 32 || !readable(params, 16 + 8 * count) || !readable(dict, 24 + 16 * count)) return out;
    for (unsigned k = 0; k < count; k++) {
        char name[64];
        if (strcmp(name_at(G64(dict + 8 + 16 * (k + 1) + 8), name, sizeof name), key)) continue;
        const uint64_t item = G64(params + 16 + 8 * k);
        if (readable(item, 0x18) && *(const uint8_t *)GP(item) == 5) /* 5 = string */
            name_at(G64(item + 16), out, cap);
        break;
    }
    return out;
}

int pero_video_on(void); /* config_hle.c */

/* a demo that plays a video: same name as the file Movie/<name>.webm, or a wrapper */
static int is_video(const char *demo) {
    static const char *const videos[] = {
        "101_0", "104_1", "105_0", "109_1", "126_0", "127_0", "128_0", "129_0", "130_0", "131_0", "132_0", "133_0",
        "134_0", "135_0", "136_0", "137_0", "138_0", "139_0", "143_0", "143_1", "143_2", "143_3", "147_0", "150_0",
        "151_0", "152_0", "153_0", "165_4", "165_5", "166_0", "655_0", "660_0", "661_0", "662_0", "663_0", "664_0",
        /* "wrapper" demos: a different name, but a video plays inside. 154_1 = Demo101_0 (King Rhoam's story) */
        "154_1"};
    if (strncmp(demo, "Demo", 4)) return 0;
    for (unsigned i = 0; i < sizeof videos / sizeof videos[0]; i++)
        if (!strcmp(demo + 4, videos[i])) return 1;
    return 0;
}

void pero_event_trace(Ctx *c) {
    const uint64_t chart = c->x[8], event = c->x[27], state = c->x[17];
    if (!readable(chart, 0x48) || !readable(event, 0x28)) return;
    const unsigned type = *(const uint8_t *)GP(event + 8);
    char flow[64], actor[64], action[64];
    name_at(G64(chart + 0x20), flow, sizeof flow);

    /* Zelda memories: a subflow passes the video name as an argument, then Demo_CallDemo {DemoName=argument}
       (flow Demo309_2). Remember that name when the subflow passes and use it once at CallDemo. */
    static char argument[64];
    if (type == 4) {
        char name[64];
        if (string_param(event, "DemoName", name, sizeof name)[0]) snprintf(argument, sizeof argument, "%s", name);
    }

    if (type == 0 && readable(state, 1) && *(const uint8_t *)GP(state) == 2
        && actor_names(chart, event, type, actor, action) && !strcmp(action, "Demo_CallDemo")) {
        char demo[64];
        if (!string_param(event, "DemoName", demo, sizeof demo)[0]) {
            snprintf(demo, sizeof demo, "%s", argument);
            argument[0] = 0;
        }
        if (is_video(demo) && !pero_video_on()) {
            *(uint8_t *)GP(state) = 4;
            hos_log("event: skip video %s (%s)", demo, flow);
            return;
        }
    }

    /* animals, enemies and materials appearing: runs all the time and says nothing about a hang */
    if (!strncmp(flow, "AutoPlacement", 13)) return;

    /* no limit any more: just do not repeat the same event every frame (window of the last 256 events) */
    static uint64_t seen[256];
    static unsigned next;
    for (unsigned i = 0; i < 256; i++)
        if (seen[i] == event) return;
    seen[next++ % 256] = event;

    const unsigned index = (unsigned)((event - G64(chart + 0x30)) / 0x28);
    if (type == 0 || type == 1) {
        if (actor_names(chart, event, type, actor, action))
            hos_log("event: %s %u %s %s.%s", flow, index, type == 0 ? "action" : "switch", actor, action);
    } else if (type == 4) {
        hos_log("event: %s %u subflow %s<%s>", flow, index, name_at(G64(event + 0x18), actor, sizeof actor),
                name_at(G64(event + 0x20), action, sizeof action));
    } else {
        hos_log("event: %s %u %s", flow, index, type == 2 ? "fork" : "join");
    }
}
