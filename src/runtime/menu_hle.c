/* The in-game "Zelda Notes" menu: press L3 + R3 at any time, or the Zelda Notes button in the game's menu.
   L1/R1 change tabs (Stats, Radar, Notes, Settings). In Notes: D-Pad up/down picks a note. In Settings: D-Pad up/down
   picks a row, left/right changes it. O closes the menu. Every change is saved at once to user/wild2recomp.cfg (config_hle.c).

   How it is connected (scripts/runtime_patch.py renames the kit's original functions to pero_kit_*):
   - input: the kit's three DualSense read functions are wrapped. While the menu is open the game (and the kit's menu)
     see a pad with nothing pressed.
   - drawing: menu_record (the kit's overlay, called every frame) is wrapped. While the menu is open we draw with the ImGui
     already in the kit's renderer. While it is closed the original is called directly, with no difference.
   - fps: hos_vi_native_interval (the vsync interval the game asks for) is wrapped for the 30 cap.
   The game is NOT paused while the menu is open. */
#include "hos.h"
#include "notes_text.h"
#include "radar.h"

/* config_hle.c */
void pero_menu_change(int row, int step);                                   /* config_hle.c */
int pero_fps_cap30(void);                                                   /* config_hle.c */
int pero_radar_on(void);                                                    /* config_hle.c */

/* ---- input ---- */
void pero_kit_pads_update(void);
int pero_kit_pad_button(void *pad, int button);
int16_t pero_kit_pad_axis(void *pad, int axis);

/* button numbers follow SDL, the same as hos_sdl_ps5.c */
enum { BTN_CIRCLE = 1, BTN_L3 = 7, BTN_R3 = 8, BTN_L1 = 9, BTN_R1 = 10, BTN_UP = 11, BTN_DOWN = 12, BTN_LEFT = 13, BTN_RIGHT = 14,
       ROWS = 7, TAB_STATS = 0, TAB_NOTES = 2, TAB_SETTINGS = 3, TABS = 4 };

static volatile int menu_open, menu_row, menu_tab = TAB_SETTINGS, menu_note;
static volatile int swallow; /* after closing: hold back input until every button is released, so O does not leak into the game */

void hos_sdl_pads_update(void) {
    static unsigned was;
    pero_kit_pads_update();
    unsigned now = 0;
    for (int i = 0; i < 15; i++)
        if (pero_kit_pad_button(NULL, i)) now |= 1u << i;
    const unsigned pressed = now & ~was, chord = 1u << BTN_L3 | 1u << BTN_R3;
    if ((now & chord) == chord && (was & chord) != chord) {
        menu_open = !menu_open;
        swallow = !menu_open;
        hos_log("wild2: menu %s", menu_open ? "open" : "close");
    } else if (menu_open) {
        if (pressed & 1u << BTN_L1) menu_tab = (menu_tab + TABS - 1) % TABS;
        if (pressed & 1u << BTN_R1) menu_tab = (menu_tab + 1) % TABS;
        if (menu_tab == TAB_NOTES) {
            if (pressed & 1u << BTN_UP) menu_note = (menu_note + PERO_NOTES - 1) % PERO_NOTES;
            if (pressed & 1u << BTN_DOWN) menu_note = (menu_note + 1) % PERO_NOTES;
        }
        if (menu_tab == TAB_SETTINGS) {
            if (pressed & 1u << BTN_UP) menu_row = (menu_row + ROWS - 1) % ROWS;
            if (pressed & 1u << BTN_DOWN) menu_row = (menu_row + 1) % ROWS;
            if (pressed & 1u << BTN_LEFT) pero_menu_change(menu_row, -1);
            if (pressed & 1u << BTN_RIGHT) pero_menu_change(menu_row, 1);
        }
        if (pressed & 1u << BTN_CIRCLE) menu_open = 0, swallow = 1, hos_log("wild2: menu close");
    } else if (swallow && !now) {
        swallow = 0;
    }
    was = now;
}

int hos_sdl_pad_button(void *pad, int button) { return menu_open || swallow ? 0 : pero_kit_pad_button(pad, button); }
int16_t hos_sdl_pad_axis(void *pad, int axis) { return menu_open || swallow ? 0 : pero_kit_pad_axis(pad, axis); }

/* porter_hle.c: the Zelda Notes button in the game's menu */
void pero_menu_open_notes(void) {
    menu_tab = TAB_STATS;
    menu_open = 1, swallow = 0;
    hos_log("wild2: menu open (Zelda Notes)");
}

/* ---- fps ---- */
int pero_kit_vi_native_interval(Ctx *c, int requested);
static volatile int game_interval = 1; /* 1 = 60 fps, 2 = 30 */

static int capped(int requested) { return pero_fps_cap30() && requested < 2 ? 2 : requested; }

int hos_vi_native_interval(Ctx *c, int requested) {
    game_interval = requested;
    pero_kit_vi_native_interval(c, capped(requested));
    return requested; /* the game still reads back its own value */
}

/* called by config_hle.c when target_fps changes (menu or edited file) */
void pero_fps_apply(void) { pero_kit_vi_native_interval(NULL, capped(game_interval)); }

/* ---- drawing (the look is in menu_draw_hle.c) ---- */
/* C++ functions in the kit's objects, called directly by their mangled names */
int _ZN5mkwvk2ui5beginEjj(uint32_t w, uint32_t h);                                         /* ImGui NewFrame */
void _ZN5mkwvk2ui6recordEP17VkCommandBuffer_Tjjj(void *cmd, uint32_t image, uint32_t w, uint32_t h); /* Render */
void pero_menu_draw(uint32_t w, uint32_t h, int tab, int selected, int stats_status, const PeroStats *stats, int radar_status,
                    const PeroRadar *radar, int note);
void pero_radar_draw(uint32_t w, uint32_t h, int status, const PeroRadar *radar);
void pero_kit_menu_record(void *cmd, uint32_t image, uint32_t w, uint32_t h);
/* the recording thread (RX_VK_RECORDER=thread) must finish before we write straight to the command buffer */
extern char pero_t_prod[] __asm__("__emutls_v._ZN5mkwvk3rec6t_prodE");
void *__emutls_get_address(void *);
void _ZN5mkwvk3rec8Recorder9wait_idleENS0_5BoundE(void *recorder, int bound);

void _ZN5mkwvk11menu_recordEP17VkCommandBuffer_Tjjj(void *cmd, uint32_t image, uint32_t w, uint32_t h) {
    const int radar = !menu_open && pero_radar_on();
    if (!menu_open && !radar) {
        pero_kit_menu_record(cmd, image, w, h);
        return;
    }
    if (!_ZN5mkwvk2ui5beginEjj(w, h)) return;
    if (menu_open) {
        PeroStats stats;
        PeroRadar data;
        const int tab = menu_tab, has_stats = pero_stats_read(&stats), has_radar = pero_radar_read(&data);
        pero_menu_draw(w, h, tab, menu_row, has_stats, &stats, has_radar, &data, menu_note);
    } else {
        /* the radar HUD replaces the kit's overlay while it is on (two ImGui frames in one present is risky) */
        PeroRadar data;
        const int status = pero_radar_read(&data);
        pero_radar_draw(w, h, status, &data);
    }
    void **recorder = __emutls_get_address(pero_t_prod);
    if (*recorder) _ZN5mkwvk3rec8Recorder9wait_idleENS0_5BoundE(*recorder, 0x30);
    _ZN5mkwvk2ui6recordEP17VkCommandBuffer_Tjjj(cmd, image, w, h);
}
