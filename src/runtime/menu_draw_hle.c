/* Look of the in-game menu (Sheikah theme). Drawing only; input and the connection to the kit are in menu_hle.c.
   Everything is drawn with ImGui shapes, sized for a 1080p screen.
   This file deliberately does not use hos.h, so it can be compiled on a Mac for previews. */
#include "notes_text.h"
#include "radar.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void pero_menu_values(int *chosen); /* config_hle.c */

/* ---- ImGui inside the kit's objects, called directly by its mangled names ---- */
typedef struct {
    float x, y;
} Vec2;
void *_ZN5ImGui21GetForegroundDrawListEv(void);
Vec2 _ZN5ImGui12CalcTextSizeEPKcS1_bf(const char *text, const char *end, _Bool hide_hash, float wrap);
float _ZN5ImGui11GetFontSizeEv(void);
double _ZN5ImGui7GetTimeEv(void);
void _ZN10ImDrawList13AddRectFilledERK6ImVec2S2_jfi(void *l, const Vec2 *a, const Vec2 *b, uint32_t c, float round, int flags);
void _ZN10ImDrawList23AddRectFilledMultiColorERK6ImVec2S2_jjjj(void *l, const Vec2 *a, const Vec2 *b, uint32_t ul, uint32_t ur,
                                                              uint32_t br, uint32_t bl);
void _ZN10ImDrawList7AddRectERK6ImVec2S2_jffi(void *l, const Vec2 *a, const Vec2 *b, uint32_t c, float round, float thick, int flags);
void _ZN10ImDrawList7AddLineERK6ImVec2S2_jf(void *l, const Vec2 *a, const Vec2 *b, uint32_t c, float thick);
void _ZN10ImDrawList9AddCircleERK6ImVec2fjif(void *l, const Vec2 *at, float r, uint32_t c, int segments, float thick);
void _ZN10ImDrawList15AddCircleFilledERK6ImVec2fji(void *l, const Vec2 *at, float r, uint32_t c, int segments);
void _ZN10ImDrawList17AddTriangleFilledERK6ImVec2S2_S2_j(void *l, const Vec2 *a, const Vec2 *b, const Vec2 *c, uint32_t colour);
void _ZN10ImDrawList13AddQuadFilledERK6ImVec2S2_S2_S2_j(void *l, const Vec2 *a, const Vec2 *b, const Vec2 *c, const Vec2 *d,
                                                        uint32_t colour);
void _ZN10ImDrawList7AddTextEP6ImFontfRK6ImVec2jPKcS6_fPK6ImVec4(void *l, void *font, float size, const Vec2 *at, uint32_t c,
                                                                 const char *text, const char *end, float wrap, const void *clip);

#define RGBA(r, g, b, a) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))
#define FADE(colour, a) (((colour) & 0x00FFFFFFu) | (uint32_t)(a) << 24)
#define CYAN RGBA(72, 208, 255, 255)
#define ORANGE RGBA(255, 164, 46, 255)
#define BRONZE RGBA(166, 128, 72, 255)
#define WHITE RGBA(232, 241, 250, 255)
#define GREY RGBA(128, 150, 178, 255)
#define INK RGBA(14, 18, 28, 255)

static void *list;
static float u; /* 1 unit = 1 pixel on a 1080p screen */

static void fill(float x0, float y0, float x1, float y1, uint32_t c, float round) {
    const Vec2 a = {x0, y0}, b = {x1, y1};
    _ZN10ImDrawList13AddRectFilledERK6ImVec2S2_jfi(list, &a, &b, c, round, 0);
}
static void gradient(float x0, float y0, float x1, float y1, uint32_t left_top, uint32_t right_top, uint32_t right_bottom,
                     uint32_t left_bottom) {
    const Vec2 a = {x0, y0}, b = {x1, y1};
    _ZN10ImDrawList23AddRectFilledMultiColorERK6ImVec2S2_jjjj(list, &a, &b, left_top, right_top, right_bottom, left_bottom);
}
static void frame(float x0, float y0, float x1, float y1, uint32_t c, float round, float thick) {
    const Vec2 a = {x0, y0}, b = {x1, y1};
    _ZN10ImDrawList7AddRectERK6ImVec2S2_jffi(list, &a, &b, c, round, thick, 0);
}
static void line(float x0, float y0, float x1, float y1, uint32_t c, float thick) {
    const Vec2 a = {x0, y0}, b = {x1, y1};
    _ZN10ImDrawList7AddLineERK6ImVec2S2_jf(list, &a, &b, c, thick);
}
static void ring(float x, float y, float r, uint32_t c, float thick) {
    const Vec2 at = {x, y};
    _ZN10ImDrawList9AddCircleERK6ImVec2fjif(list, &at, r, c, 48, thick);
}
static void dot(float x, float y, float r, uint32_t c) {
    const Vec2 at = {x, y};
    _ZN10ImDrawList15AddCircleFilledERK6ImVec2fji(list, &at, r, c, 32);
}
static void triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c) {
    const Vec2 a = {x0, y0}, b = {x1, y1}, d = {x2, y2};
    _ZN10ImDrawList17AddTriangleFilledERK6ImVec2S2_S2_j(list, &a, &b, &d, c);
}
static void diamond(float x, float y, float r, uint32_t c) {
    const Vec2 a = {x, y - r}, b = {x + r, y}, d = {x, y + r}, e = {x - r, y};
    _ZN10ImDrawList13AddQuadFilledERK6ImVec2S2_S2_S2_j(list, &a, &b, &d, &e, c);
}

static float text_width(float size, const char *s) {
    return _ZN5ImGui12CalcTextSizeEPKcS1_bf(s, NULL, 0, -1.0f).x * size / _ZN5ImGui11GetFontSizeEv();
}
static void text(float size, float x, float y, uint32_t c, const char *s) {
    const Vec2 at = {x, y};
    _ZN10ImDrawList7AddTextEP6ImFontfRK6ImVec2jPKcS6_fPK6ImVec4(list, NULL, size, &at, c, s, NULL, 0.0f, NULL);
}
static void text_centre(float size, float x, float y, uint32_t c, const char *s) { text(size, x - text_width(size, s) / 2, y, c, s); }
/* spaced-out letters, for titles */
static void text_spaced(float size, float x, float y, float gap, uint32_t c, const char *s) {
    for (; *s; s++) {
        const char one[2] = {*s, 0};
        text(size, x, y, c, one);
        x += text_width(size, one) + gap;
    }
}

/* our own emblem: layered rings, 8 spokes, orange core */
static void emblem(float x, float y, float glow) {
    static const float dir[8][2] = {{1, 0},  {0.707f, 0.707f},   {0, 1},  {-0.707f, 0.707f},
                                    {-1, 0}, {-0.707f, -0.707f}, {0, -1}, {0.707f, -0.707f}};
    dot(x, y, 46 * u, FADE(CYAN, 20 + (int)(30 * glow)));
    ring(x, y, 40 * u, CYAN, 3 * u);
    ring(x, y, 26 * u, FADE(CYAN, 150), 2 * u);
    for (int i = 0; i < 8; i++)
        line(x + dir[i][0] * 30 * u, y + dir[i][1] * 30 * u, x + dir[i][0] * (i & 1 ? 37 : 49) * u,
             y + dir[i][1] * (i & 1 ? 37 : 49) * u, CYAN, 3 * u);
    diamond(x, y, 17 * u, ORANGE);
    diamond(x, y, 7 * u, INK);
}

/* panel corner: bronze bracket + small diamond. sx, sy = direction into the panel */
static void corner(float x, float y, float sx, float sy) {
    line(x - sx * 8 * u, y - sy * 8 * u, x + sx * 58 * u, y - sy * 8 * u, BRONZE, 4 * u);
    line(x - sx * 8 * u, y - sy * 8 * u, x - sx * 8 * u, y + sy * 58 * u, BRONZE, 4 * u);
    diamond(x - sx * 8 * u, y - sy * 8 * u, 10 * u, ORANGE);
}

enum { ROWS = 7 }; /* same as menu_hle.c */
static const char *const names[ROWS] = {"Durability", "Stamina", "Rune Cooldown", "Champion Charge", "Fog", "FPS Limit", "Radar HUD"};
static const char *const help[ROWS] = {"How long weapons, shields and bows last", "Stamina while climbing, running and gliding",
                                       "Remote Bomb and Stasis recharge time", "Recharge of the four champion abilities",
                                       "Distant haze. Restart the game to apply", "30 = capped at 30 fps.  60 = follow the game",
                                       "Nearest Shrines and Koroks in the corner"};
static const char *const choices[ROWS][4] = {{"1x", "2x", "4x", "Infinite"},
                                             {"Normal", "Infinite"},
                                             {"Normal", "Instant"},
                                             {"Normal", "4x Faster", "Instant"},
                                             {"Normal", "Light", "Off"},
                                             {"30", "60"},
                                             {"Off", "On"}};
static const int count[ROWS] = {4, 2, 2, 3, 3, 2, 2};

/* side-by-side options; the active one is filled */
static void segments(float x0, float y0, float x1, float y1, int row, int chosen, int active) {
    const float gap = 8 * u, w = (x1 - x0 - gap * (count[row] - 1)) / count[row];
    for (int i = 0; i < count[row]; i++) {
        const float a = x0 + i * (w + gap), b = a + w;
        if (i == chosen) {
            fill(a, y0, b, y1, active ? ORANGE : FADE(CYAN, 70), 6 * u);
            if (active) frame(a - 2 * u, y0 - 2 * u, b + 2 * u, y1 + 2 * u, FADE(ORANGE, 120), 8 * u, 2 * u);
        } else {
            frame(a, y0, b, y1, FADE(CYAN, active ? 90 : 45), 6 * u, 1.5f * u);
        }
        text_centre(28 * u, (a + b) / 2, (y0 + y1) / 2 - 14 * u, i == chosen ? (active ? INK : WHITE) : GREY, choices[row][i]);
    }
}

/* ---- radar HUD (top right corner) ---- */
/* arrow: up on the screen = in front of Link */
static void arrow(float x, float y, float r, float bearing, uint32_t c) {
    /* notched arrow shape: with a plain triangle the direction is easy to misread */
    const float fx = sinf(bearing), fy = -cosf(bearing), rx = -fy, ry = fx;
#define P(f, side) x + (fx * (f) + rx * (side)) * r, y + (fy * (f) + ry * (side)) * r
    triangle(P(1.15f, 0), P(-0.85f, 0.85f), P(-0.3f, 0), c);
    triangle(P(1.15f, 0), P(-0.3f, 0), P(-0.85f, -0.85f), c);
#undef P
}

static float radar_list(float x, float y, float w, const char *title, int done, int total, const PeroRadarItem *item, int items,
                        uint32_t colour) {
    char s[48];
    text_spaced(26 * u, x + 22 * u, y, 3 * u, colour, title);
    snprintf(s, sizeof s, "%d / %d", done, total);
    text(24 * u, x + w - 22 * u - text_width(24 * u, s), y + 1 * u, GREY, s);
    y += 40 * u;
    if (!items) text(24 * u, x + 22 * u, y, GREY, "All found!"), y += 36 * u;
    if (items > PERO_RADAR_HUD) items = PERO_RADAR_HUD;
    for (int i = 0; i < items; i++, y += 36 * u) {
        arrow(x + 42 * u, y + 13 * u, 15 * u, item[i].bearing, colour);
        snprintf(s, sizeof s, "%d m", (int)(item[i].metres + 0.5f));
        text(26 * u, x + 80 * u, y, WHITE, s);
        if (item[i].shrine >= 0) {
            text(22 * u, x + w - 22 * u - text_width(22 * u, item[i].name), y + 2 * u, GREY, item[i].name);
        } else if (item[i].metres <= 12) {
            text(22 * u, x + w - 22 * u - text_width(22 * u, "NEARBY!"), y + 2 * u, colour, "NEARBY!");
        }
    }
    return y;
}

void pero_radar_draw(uint32_t screen_w, uint32_t screen_h, int status, const PeroRadar *radar) {
    list = _ZN5ImGui21GetForegroundDrawListEv();
    u = screen_h / 1080.0f;
    const float w = 430 * u, x = screen_w - w - 32 * u, y = 32 * u;
    const int ns = radar->shrines > PERO_RADAR_HUD ? PERO_RADAR_HUD : radar->shrines ? radar->shrines : 1;
    const int nk = radar->koroks > PERO_RADAR_HUD ? PERO_RADAR_HUD : radar->koroks ? radar->koroks : 1;
    const float h = status == 1 ? (204 + 36 * (ns + nk)) * u : 92 * u;
    gradient(x, y, x + w, y + h, RGBA(14, 30, 50, 190), RGBA(10, 22, 40, 190), RGBA(4, 8, 16, 200), RGBA(6, 12, 22, 200));
    frame(x, y, x + w, y + h, FADE(BRONZE, 220), 0, 2 * u);
    diamond(x + 30 * u, y + 30 * u, 9 * u, CYAN);
    text_spaced(26 * u, x + 50 * u, y + 17 * u, 4 * u, WHITE, "SHEIKAH RADAR");
    if (status != 1) {
        text(22 * u, x + 22 * u, y + 54 * u, GREY,
             status == -1 ? "Waiting for Link..." : status == -2 ? "Waiting for save data..." : "No coordinate table in this build");
        return;
    }
    line(x + 16 * u, y + 56 * u, x + w - 16 * u, y + 56 * u, FADE(CYAN, 110), 1.5f * u);
    float at = radar_list(x, y + 68 * u, w, "SHRINES", radar->shrine_done, radar->shrine_total, radar->shrine, radar->shrines, ORANGE);
    at = radar_list(x, at + 8 * u, w, "KOROKS", radar->korok_done, radar->korok_total, radar->korok, radar->koroks,
                    RGBA(150, 224, 110, 255));
    text(20 * u, x + 22 * u, y + h - 26 * u, FADE(GREY, 200), "Arrow up = where Link is facing");
}

/* ---- Stats tab: hidden statistics ---- */
#define GREEN RGBA(150, 224, 110, 255)
#define SILVER RGBA(198, 210, 224, 255)
#define GOLD RGBA(255, 206, 72, 255)

static void card(float x, float y, float w, float h, const char *label, const char *value, const char *note, uint32_t colour) {
    gradient(x, y, x + w, y + h, FADE(CYAN, 36), FADE(CYAN, 18), FADE(CYAN, 6), FADE(CYAN, 14));
    frame(x, y, x + w, y + h, FADE(CYAN, 80), 8 * u, 1.5f * u);
    fill(x, y + 14 * u, x + 5 * u, y + h - 14 * u, colour, 0);
    text_centre(22 * u, x + w / 2, y + 14 * u, GREY, label);
    text_centre(52 * u, x + w / 2, y + 44 * u, WHITE, value);
    if (note) text_centre(19 * u, x + w / 2, y + h - 30 * u, FADE(GREY, 220), note);
}

/* medals: Bronze 25%, Silver 50%, Gold 100% */
static void medal(float x, float y, float r, int done, int total) {
    const int tier = total <= 0 ? 0 : done >= total ? 3 : done * 2 >= total ? 2 : done * 4 >= total ? 1 : 0;
    const uint32_t c = tier == 3 ? GOLD : tier == 2 ? SILVER : tier == 1 ? RGBA(205, 127, 70, 255) : FADE(GREY, 90);
    triangle(x - r * 0.8f, y - r * 1.5f, x - r * 0.1f, y - r * 0.4f, x - r * 0.7f, y - r * 0.2f, FADE(c, 200));
    triangle(x + r * 0.8f, y - r * 1.5f, x + r * 0.1f, y - r * 0.4f, x + r * 0.7f, y - r * 0.2f, FADE(c, 200));
    dot(x, y, r, c);
    ring(x, y, r * 0.68f, INK, 2 * u);
    if (tier) diamond(x, y, r * 0.36f, INK);
}

static void progress(float x, float y, float w, const char *label, int done, int total, uint32_t colour) {
    char s[48];
    medal(x + 16 * u, y + 24 * u, 14 * u, done, total);
    text(28 * u, x + 48 * u, y, colour, label);
    snprintf(s, sizeof s, "%d / %d", done, total);
    text(28 * u, x + w - text_width(28 * u, s), y, WHITE, s);
    fill(x + 48 * u, y + 36 * u, x + w, y + 52 * u, FADE(CYAN, 30), 8 * u);
    if (done > 0 && total > 0) fill(x + 48 * u, y + 36 * u, x + 48 * u + (w - 48 * u) * done / total, y + 52 * u, colour, 8 * u);
    frame(x + 48 * u, y + 36 * u, x + w, y + 52 * u, FADE(CYAN, 90), 8 * u, 1.5f * u);
}

static void number(char *s, size_t n, int value) {
    if (value < 0) snprintf(s, n, "-");
    else snprintf(s, n, "%d", value);
}

static void stats_page(float x, float y, float w, int status, const PeroStats *st) {
    if (status != 1) {
        text_centre(32 * u, x + w / 2, y + 200 * u, GREY, "Load a save to see your records");
        return;
    }
    char v[48], note[48];
    const float gap = 18 * u, cw = (w - 2 * gap) / 3, ch = 130 * u;
    number(v, sizeof v, st->score);
    card(x, y, cw, ch, "ENEMY SCALE SCORE", v, "Only stronger foes add to it", RGBA(240, 100, 100, 255));
    if (st->playtime < 0) snprintf(v, sizeof v, "-");
    else snprintf(v, sizeof v, "%d:%02d:%02d", st->playtime / 3600, st->playtime / 60 % 60, st->playtime % 60);
    card(x + cw + gap, y, cw, ch, "PLAYTIME", v, "hours : minutes : seconds", CYAN);
    snprintf(v, sizeof v, "%d / %d", st->visited, st->places);
    card(x + 2 * (cw + gap), y, cw, ch, "VISITED LOCATIONS", v, "Named places found", GREEN);
    snprintf(v, sizeof v, "%d / %d", st->pictures, st->picture_total);
    card(x, y + ch + gap, cw, ch, "HYRULE COMPENDIUM", v, "Entries registered", ORANGE);
    number(v, sizeof v, st->mon);
    card(x + cw + gap, y + ch + gap, cw, ch, "KILTON MON", v, "Monster shop currency", RGBA(190, 140, 255, 255));

    /* champion relics, in the sixth card */
    const float rx = x + 2 * (cw + gap), ry = y + ch + gap;
    gradient(rx, ry, rx + cw, ry + ch, FADE(CYAN, 36), FADE(CYAN, 18), FADE(CYAN, 6), FADE(CYAN, 14));
    frame(rx, ry, rx + cw, ry + ch, FADE(CYAN, 80), 8 * u, 1.5f * u);
    text_centre(22 * u, rx + cw / 2, ry + 14 * u, GREY, "CHAMPION RELICS");
    static const char *const who[4] = {"Gerudo", "Goron", "Rito", "Zora"};
    for (int i = 0; i < 4; i++) {
        const float cx = rx + cw * (i + 0.5f) / 4;
        const int have = st->relic[i];
        diamond(cx, ry + 62 * u, 17 * u, have == 2 ? GOLD : have ? CYAN : FADE(GREY, 70));
        diamond(cx, ry + 62 * u, 7 * u, INK);
        text_centre(19 * u, cx, ry + 84 * u, have ? WHITE : GREY, who[i]);
        text_centre(16 * u, cx, ry + 106 * u, have == 2 ? GOLD : have ? CYAN : FADE(GREY, 160), have == 2 ? "DLC+" : have ? "OWNED" : "LOCKED");
    }

    const float py = y + 2 * ch + gap + 36 * u;
    progress(x, py, w, "Shrines cleared", st->shrine_done, st->shrine_total, ORANGE);
    progress(x, py + 70 * u, w, "Koroks found", st->korok_done, st->korok_total, GREEN);

    text_spaced(22 * u, x, py + 152 * u, 4 * u, CYAN, "MINI-BOSSES");
    static const char *const boss[3] = {"Hinox", "Talus", "Molduga"};
    static const int of[3] = {40, 40, 4};
    const int got[3] = {st->hinox, st->talus, st->molduga};
    const float bw = (w - 2 * gap) / 3;
    for (int i = 0; i < 3; i++) {
        const float bx = x + i * (bw + gap), by = py + 184 * u;
        const int done = got[i] < 0 ? 0 : got[i] > of[i] ? of[i] : got[i];
        progress(bx, by, bw, boss[i], done, of[i], BRONZE);
    }
    snprintf(note, sizeof note, "Medals: Bronze 25%%  |  Silver 50%%  |  Gold 100%%");
    text_centre(20 * u, x + w / 2, py + 254 * u, FADE(GREY, 200), note);
}

/* ---- Radar tab: sonar on the left, list on the right ---- */
/* the live part of the radar (sweep, dots, Link): shared by the old drawing and the template picture */
static void sonar_live(float cx, float cy, float r, const PeroRadar *radar) {
    const float range = 500.0f, turn = (float)(_ZN5ImGui7GetTimeEv() / 3.0 - (long long)(_ZN5ImGui7GetTimeEv() / 3.0)) * 6.2831853f;
    for (int i = 0; i < 14; i++) { /* sweep trail, fading out */
        const float a = turn - i * 0.055f, b = a - 0.055f;
        triangle(cx, cy, cx + sinf(a) * r, cy - cosf(a) * r, cx + sinf(b) * r, cy - cosf(b) * r, FADE(CYAN, 70 - i * 5));
    }
    for (int kind = 0; kind < 2; kind++) {
        const PeroRadarItem *item = kind ? radar->shrine : radar->korok;
        for (int i = (kind ? radar->shrines : radar->koroks) - 1; i >= 0; i--) {
            const int far = item[i].metres > range;
            const float d = (far ? 1.0f : item[i].metres / range) * (r - 14 * u);
            const float px = cx + sinf(item[i].bearing) * d, py = cy - cosf(item[i].bearing) * d;
            const uint32_t c = FADE(kind ? ORANGE : GREEN, far ? 110 : 255);
            if (!far) dot(px, py, 14 * u, FADE(c, 45));
            if (kind) diamond(px, py, 10 * u, c);
            else dot(px, py, 7 * u, c);
        }
    }
    triangle(cx, cy - 18 * u, cx - 13 * u, cy + 13 * u, cx, cy + 6 * u, WHITE); /* Link, always facing up */
    triangle(cx, cy - 18 * u, cx, cy + 6 * u, cx + 13 * u, cy + 13 * u, WHITE);
}

static void sonar(float cx, float cy, float r, const PeroRadar *radar) {
    dot(cx, cy, r + 10 * u, FADE(CYAN, 16));
    dot(cx, cy, r, RGBA(6, 22, 34, 255));
    sonar_live(cx, cy, r, radar);
    for (int i = 1; i <= 3; i++) ring(cx, cy, r * i / 3, FADE(CYAN, i == 3 ? 220 : 70), (i == 3 ? 3 : 1.5f) * u);
    line(cx - r, cy, cx + r, cy, FADE(CYAN, 45), 1 * u);
    line(cx, cy - r, cx, cy + r, FADE(CYAN, 45), 1 * u);
    for (int i = 0; i < 36; i++) {
        const float a = i * 0.17453f, in = i % 9 ? 0.96f : 0.91f;
        line(cx + sinf(a) * r * in, cy - cosf(a) * r * in, cx + sinf(a) * r, cy - cosf(a) * r, FADE(CYAN, 130), 1.5f * u);
    }
}

static void radar_list_tab(float x, float y, float w, const char *title, const PeroRadarItem *item, int items, uint32_t colour) {
    char s[48];
    text_spaced(26 * u, x, y, 4 * u, colour, title);
    line(x, y + 36 * u, x + w, y + 36 * u, FADE(colour, 150), 2 * u);
    if (!items) text(26 * u, x + 16 * u, y + 50 * u, GREY, "All found!");
    for (int i = 0; i < items && i < PERO_RADAR_LIST; i++) {
        const float top = y + (44 + i * 46) * u, middle = top + 20 * u;
        fill(x, top, x + w, top + 40 * u, FADE(CYAN, i ? 14 : 38), 6 * u);
        arrow(x + 30 * u, middle, 15 * u, item[i].bearing, colour);
        snprintf(s, sizeof s, "%d m", (int)(item[i].metres + 0.5f));
        text(28 * u, x + 64 * u, middle - 14 * u, WHITE, s);
        const char *tag = item[i].shrine >= 0 ? item[i].name : item[i].metres <= 12 ? "NEARBY!" : "";
        text(24 * u, x + w - 16 * u - text_width(24 * u, tag), middle - 12 * u, item[i].shrine >= 0 ? GREY : colour, tag);
    }
}

static void radar_page(float x, float y, float w, int status, const PeroRadar *radar) {
    if (status != 1) {
        text_centre(32 * u, x + w / 2, y + 200 * u, GREY,
                    status == -1 ? "Waiting for Link..." : status == -2 ? "Load a save to use the radar" : "No coordinate table in this build");
        return;
    }
    const float r = 270 * u, cx = x + 300 * u, cy = y + 286 * u;
    sonar(cx, cy, r, radar);
    text_centre(20 * u, cx, y + 572 * u, GREY, "Ring = 500 m.  Up = where Link is facing.");
    const float lx = x + 660 * u, lw = w - 660 * u;
    radar_list_tab(lx, y, lw, "SHRINES", radar->shrine, radar->shrines, ORANGE);
    radar_list_tab(lx, y + 300 * u, lw, "KOROKS", radar->korok, radar->koroks, GREEN);
}

/* ---- Notes tab: list of areas on the left, history on the right ---- */
static void paragraph(float x, float y, float w, float size, float lead, uint32_t c, const char *s) {
    char line_text[200] = "", word[64];
    while (*s) {
        int n = 0;
        while (*s && *s != ' ' && n < 63) word[n++] = *s++;
        word[n] = 0;
        while (*s == ' ') s++;
        char longer[280];
        snprintf(longer, sizeof longer, "%s%s%s", line_text, *line_text ? " " : "", word);
        if (*line_text && (text_width(size, longer) > w || strlen(longer) >= sizeof line_text)) {
            text(size, x, y, c, line_text);
            y += lead;
            snprintf(line_text, sizeof line_text, "%s", word);
        } else {
            snprintf(line_text, sizeof line_text, "%s", longer);
        }
    }
    if (*line_text) text(size, x, y, c, line_text);
}

static void notes_page(float x, float y, float w, int status, const PeroStats *st, int selected) {
    if (status != 1) {
        text_centre(32 * u, x + w / 2, y + 200 * u, GREY, "Load a save to open the archive");
        return;
    }
    const float lw = 450 * u;
    int open = 0;
    for (int i = 0; i < PERO_NOTES; i++) {
        const int on = i == selected, known = st->notes >> i & 1;
        const float top = y + i * 32.5f * u;
        open += known;
        if (on) fill(x, top, x + lw, top + 31 * u, FADE(ORANGE, 210), 5 * u);
        diamond(x + 18 * u, top + 15 * u, 6 * u, on ? INK : known ? CYAN : FADE(GREY, 90));
        text(23 * u, x + 38 * u, top + 4 * u, on ? INK : known ? WHITE : FADE(GREY, 150), known ? pero_notes[i].title : "- - - - - -");
    }
    const float bx = x + lw + 40 * u, bw = w - lw - 40 * u;
    gradient(bx, y, bx + bw, y + 584 * u, FADE(CYAN, 30), FADE(CYAN, 12), FADE(CYAN, 4), FADE(CYAN, 16));
    frame(bx, y, bx + bw, y + 584 * u, FADE(BRONZE, 220), 0, 2 * u);
    const int known = st->notes >> selected & 1;
    text_spaced(36 * u, bx + 40 * u, y + 40 * u, 2 * u, known ? ORANGE : GREY, known ? pero_notes[selected].title : "Undiscovered");
    line(bx + 40 * u, y + 96 * u, bx + bw - 40 * u, y + 96 * u, FADE(CYAN, 130), 1.5f * u);
    paragraph(bx + 40 * u, y + 130 * u, bw - 80 * u, 30 * u, 48 * u, known ? WHITE : GREY,
              known ? pero_notes[selected].text : "Visit this area to add its record to the archive.");
    char s[48];
    snprintf(s, sizeof s, "Archive  %d / %d", open, PERO_NOTES);
    text(24 * u, bx + bw - 40 * u - text_width(24 * u, s), y + 540 * u, CYAN, s);
}

/* ---- Sheikah Slate background: fine grid and contour lines ---- */
static void terrain(float x0, float y0, float x1, float y1) {
    for (float gx = x0 + 48 * u; gx < x1; gx += 48 * u) line(gx, y0, gx, y1, FADE(CYAN, 13), 1);
    for (float gy = y0 + 48 * u; gy < y1; gy += 48 * u) line(x0, gy, x1, gy, FADE(CYAN, 13), 1);
    const float centre[2][2] = {{x0 + (x1 - x0) * 0.18f, y0 + (y1 - y0) * 0.78f}, {x0 + (x1 - x0) * 0.86f, y0 + (y1 - y0) * 0.24f}};
    for (int hill = 0; hill < 2; hill++)
        for (int level = 1; level <= 8; level++) {
            float px = 0, py = 0;
            for (int i = 0; i <= 72; i++) {
                const float a = i * 0.0872665f, wob = 1.0f + 0.16f * sinf(a * 3 + hill * 2 + level * 0.35f) + 0.09f * sinf(a * 5 + level * 0.6f);
                const float qx = centre[hill][0] + cosf(a) * level * 46 * u * wob, qy = centre[hill][1] + sinf(a) * level * 34 * u * wob;
                if (i && px > x0 && px < x1 && py > y0 && py < y1 && qx > x0 && qx < x1 && qy > y0 && qy < y1)
                    line(px, py, qx, qy, FADE(CYAN, 26), 1.5f * u);
                px = qx, py = qy;
            }
        }
}

/* ---- Settings tab ---- */
static void settings_page(float x, float y, float w, int selected, float glow) {
    int chosen[ROWS] = {0};
    pero_menu_values(chosen);
    for (int i = 0; i < ROWS; i++) {
        const float top = y + i * 68 * u, bottom = top + 66 * u;
        const int on = i == selected;
        if (on) {
            gradient(x, top, x + w, bottom, FADE(CYAN, 90), FADE(CYAN, 14), FADE(CYAN, 14), FADE(CYAN, 90));
            fill(x, top, x + 6 * u, bottom, CYAN, 0);
            line(x, top, x + w, top, FADE(CYAN, 120), 1.5f * u);
            line(x, bottom, x + w, bottom, FADE(CYAN, 120), 1.5f * u);
            diamond(x + 36 * u, top + 33 * u, (10 + 3 * glow) * u, ORANGE);
            triangle(x + 430 * u, top + 33 * u, x + 448 * u, top + 21 * u, x + 448 * u, top + 45 * u, ORANGE);
            triangle(x + w - 12 * u, top + 33 * u, x + w - 30 * u, top + 21 * u, x + w - 30 * u, top + 45 * u, ORANGE);
        } else {
            diamond(x + 36 * u, top + 33 * u, 6 * u, FADE(CYAN, 120));
        }
        text(34 * u, x + 70 * u, top + 16 * u, on ? WHITE : GREY, names[i]);
        segments(x + 466 * u, top + 10 * u, x + w - 46 * u, bottom - 10 * u, i, chosen[i], on);
    }
    text_centre(28 * u, x + w / 2, y + 556 * u, FADE(CYAN, 230), help[selected]);
}

/* ---- tabs over the template pictures ---- */
typedef struct {
    void *data;
    uint64_t id;
} TexRef; /* ImTextureRef */
const uint8_t *pero_notes_art(int *w, int *h); /* notes_art_hle.c */
void *_ZN5ImGui8MemAllocEm(size_t n);
void _ZN13ImTextureData6CreateE15ImTextureFormatii(void *t, int format, int w, int h);
void _ZN5ImGui19RegisterUserTextureEP13ImTextureData(void *t);
void _ZN10ImDrawList8AddImageE12ImTextureRefRK6ImVec2S3_S3_S3_j(void *l, TexRef t, const Vec2 *a, const Vec2 *b, const Vec2 *ua,
                                                              const Vec2 *ub, uint32_t c);

/* Register the picture only once; ImGui uploads it to the GPU itself. Offsets follow ImGui 1.92.9b:
   ImTextureData { int Status @0x04 (1 = Destroyed); ...; unsigned char *Pixels @0x30 } */
static void *art_texture(void) {
    static void *tex;
    static int tried;
    if (tried) return tex;
    tried = 1;
    int w, h;
    const uint8_t *pixels = pero_notes_art(&w, &h);
    if (!pixels) return NULL;
    uint8_t *t = _ZN5ImGui8MemAllocEm(256); /* the real struct is about 0x70 bytes */
    memset(t, 0, 256);
    *(int *)(t + 4) = 1;
    _ZN13ImTextureData6CreateE15ImTextureFormatii(t, 0 /* RGBA32 */, w, h);
    memcpy(*(void **)(t + 0x30), pixels, (size_t)w * h * 4);
    _ZN5ImGui19RegisterUserTextureEP13ImTextureData(t);
    return tex = t;
}

/* All numbers below were measured on the 1344x756 template; ax/ay convert them to the real screen. */
static float art_left;
static float ax(float sx) { return art_left + sx * (1920.0f / 1344.0f) * u; }
static float ay(float sy) { return sy * (1920.0f / 1344.0f) * u; }

/* 2x2 atlas, 1034x725 cells: Stats, Radar, Notes, Settings */
static void art_header(void *tex, uint32_t screen_w, int tab) {
    static const char *const tabs[4] = {"STATS", "RADAR", "NOTES", "SETTINGS"};
    art_left = screen_w / 2.0f - 960 * u;
    const float tu = (tab % 2) * 0.5f, tv = (tab / 2) * 0.5f;
    const Vec2 a = {ax(155), ay(16)}, b = {ax(155 + 1034), ay(16 + 725)};
    const Vec2 ua = {tu + 0.5f / 2068, tv + 0.5f / 1450}, ub = {tu + 1033.5f / 2068, tv + 724.5f / 1450};
    const TexRef ref = {tex, 0};
    _ZN10ImDrawList8AddImageE12ImTextureRefRK6ImVec2S3_S3_S3_j(list, ref, &a, &b, &ua, &ub, 0xFFFFFFFFu);
    for (int i = 0; i < 4; i++) {
        const float x0 = 275 + 200.0f * i, x1 = x0 + 187;
        if (i == tab) fill(ax(x0 + 3), ay(145), ax(x1 - 3), ay(179), ORANGE, 6 * u);
        text_centre(30 * u, ax((x0 + x1) / 2), ay(162) - 15 * u, i == tab ? INK : WHITE, tabs[i]);
    }
}

static void art_footer(int tab) {
    const float fy = ay(697);
    float fx = ax(228);
    if (tab >= 2) {
        fill(fx - 6 * u, fy - 17 * u, fx + 6 * u, fy + 17 * u, WHITE, 2 * u);
        fill(fx - 17 * u, fy - 6 * u, fx + 17 * u, fy + 6 * u, WHITE, 2 * u);
        text(28 * u, fx + 30 * u, fy - 14 * u, WHITE, tab == 2 ? "Select note" : "Select / change");
        fx = ax(455);
    }
    ring(fx, fy, 16 * u, RGBA(240, 110, 110, 255), 3 * u);
    ring(fx, fy, 8 * u, RGBA(240, 110, 110, 255), 3 * u);
    text(28 * u, fx + 28 * u, fy - 14 * u, WHITE, "Close");
    static const char hint[] = "L1 / R1 change tab  |  L3+R3 opens this";
    text(25 * u, ax(1133) - text_width(25 * u, hint), fy - 12 * u, FADE(WHITE, 200), hint);
}

/* text centred on a point (template coordinates) */
static void mid_text(float size, float sx, float sy, uint32_t c, const char *s) { text_centre(size * u, ax(sx), ay(sy) - size * u / 2, c, s); }
static void left_text(float size, float sx, float sy, uint32_t c, const char *s) { text(size * u, ax(sx), ay(sy) - size * u / 2, c, s); }
static void right_text(float size, float sx, float sy, uint32_t c, const char *s) {
    text(size * u, ax(sx) - text_width(size * u, s), ay(sy) - size * u / 2, c, s);
}

static void bar(float x0, float y0, float x1, float y1, int done, int total, uint32_t c) {
    if (done <= 0 || total <= 0) return;
    const float part = done >= total ? 1.0f : (float)done / total;
    float end = x0 + 2 + (x1 - x0 - 4) * part;
    if (end < x0 + 10) end = x0 + 10; /* small values stay visible */
    fill(ax(x0 + 2), ay(y0 + 2), ax(end), ay(y1 - 2), c, 5 * u);
}

static void stats_art(const PeroStats *st) {
    static const float col[3] = {210, 522, 834}, row[2] = {221, 324};
    static const char *const label[5] = {"ENEMY SCALE SCORE", "PLAYTIME", "VISITED LOCATIONS", "HYRULE COMPENDIUM", "KILTON MON"};
    static const char *const note[5] = {"Only stronger foes add to it", "hours : minutes : seconds", "Named places found",
                                        "Entries registered", "Monster shop currency"};
    char v[5][48];
    number(v[0], sizeof v[0], st->score);
    if (st->playtime < 0) snprintf(v[1], sizeof v[1], "-");
    else snprintf(v[1], sizeof v[1], "%d:%02d:%02d", st->playtime / 3600, st->playtime / 60 % 60, st->playtime % 60);
    snprintf(v[2], sizeof v[2], "%d / %d", st->visited, st->places);
    snprintf(v[3], sizeof v[3], "%d / %d", st->pictures, st->picture_total);
    number(v[4], sizeof v[4], st->mon);
    for (int i = 0; i < 5; i++) {
        const float cx = col[i % 3] + 149.5f, top = row[i / 3];
        mid_text(22, cx, top + 17, GREY, label[i]);
        mid_text(52, cx, top + 48, WHITE, v[i]);
        mid_text(19, cx, top + 77, GREY, note[i]);
    }

    static const char *const who[4] = {"Gerudo", "Goron", "Rito", "Zora"};
    mid_text(22, 983.5f, row[1] + 17, GREY, "CHAMPION RELICS");
    for (int i = 0; i < 4; i++) {
        const float cx = col[2] + 299 * (i + 0.5f) / 4;
        const int have = st->relic[i];
        diamond(ax(cx), ay(row[1] + 43), 16 * u, have == 2 ? GOLD : have ? CYAN : FADE(GREY, 70));
        diamond(ax(cx), ay(row[1] + 43), 7 * u, INK);
        mid_text(19, cx, row[1] + 64, have ? WHITE : GREY, who[i]);
        mid_text(16, cx, row[1] + 79, have == 2 ? GOLD : have ? CYAN : FADE(GREY, 160), have == 2 ? "DLC+" : have ? "OWNED" : "LOCKED");
    }

    char s[48];
    left_text(28, 243, 449, ORANGE, "Shrines cleared");
    snprintf(s, sizeof s, "%d / %d", st->shrine_done, st->shrine_total);
    right_text(28, 1133, 449, WHITE, s);
    bar(243, 465, 1133, 478, st->shrine_done, st->shrine_total, ORANGE);
    left_text(28, 243, 499, GREEN, "Koroks found");
    snprintf(s, sizeof s, "%d / %d", st->korok_done, st->korok_total);
    right_text(28, 1133, 499, WHITE, s);
    bar(243, 515, 1133, 528, st->korok_done, st->korok_total, GREEN);

    left_text(20, 210, 561, CYAN, "MINI-BOSSES");
    static const char *const boss[3] = {"Hinox", "Talus", "Molduga"};
    static const float track[3][2] = {{243, 509}, {556, 821}, {868, 1133}};
    static const int of[3] = {40, 40, 4};
    const int got[3] = {st->hinox, st->talus, st->molduga};
    for (int i = 0; i < 3; i++) {
        const int done = got[i] < 0 ? 0 : got[i] > of[i] ? of[i] : got[i];
        /* bar colour follows the medal */
        const uint32_t c = done >= of[i] ? GOLD : done * 2 >= of[i] ? SILVER : done * 4 >= of[i] ? RGBA(205, 127, 70, 255) : FADE(CYAN, 190);
        left_text(27, track[i][0], 583, WHITE, boss[i]);
        snprintf(s, sizeof s, "%d / %d", done, of[i]);
        right_text(27, track[i][1], 583, WHITE, s);
        bar(track[i][0], 594, track[i][1], 608, done, of[i], c);
    }
    mid_text(20, 671.5f, 635, FADE(GREY, 220), "Medals: Bronze 25%  |  Silver 50%  |  Gold 100%");
}

static void radar_rows(const PeroRadarItem *item, int items, const float *row_y, uint32_t colour) {
    if (!items) left_text(26, 690, row_y[0] + 13, GREY, "All found!");
    char s[48];
    for (int i = 0; i < items && i < PERO_RADAR_LIST && i < 5; i++) {
        const float mid = row_y[i] + 13;
        if (!i) fill(ax(675), ay(row_y[i] + 3), ax(1130), ay(row_y[i] + 23), FADE(CYAN, 45), 4 * u);
        arrow(ax(696), ay(mid), 14 * u, item[i].bearing, colour);
        snprintf(s, sizeof s, "%d m", (int)(item[i].metres + 0.5f));
        left_text(27, 716, mid, WHITE, s);
        right_text(24, 1118, mid, item[i].shrine >= 0 ? GREY : colour,
                   item[i].shrine >= 0 ? item[i].name : item[i].metres <= 12 ? "NEARBY!" : "");
    }
}

static void radar_art(const PeroRadar *radar) {
    static const float shrine_y[5] = {253, 285, 318, 350, 382}, korok_y[5] = {463, 495, 527, 560, 592};
    sonar_live(ax(420), ay(421), 186 * (1920.0f / 1344.0f) * u, radar);
    mid_text(20, 420, 645, GREY, "Ring = 500 m.  Up = where Link is facing.");
    radar_rows(radar->shrine, radar->shrines, shrine_y, ORANGE);
    radar_rows(radar->korok, radar->koroks, korok_y, GREEN);
}

static void notes_art(const PeroStats *st, int selected) {
    int open = 0;
    for (int i = 0; i < PERO_NOTES; i++) {
        const int on = i == selected, known = st->notes >> i & 1;
        const float top = 229 + i * 22.0f;
        open += known;
        if (on) fill(ax(217), ay(top), ax(517), ay(top + 21.5f), FADE(ORANGE, 215), 5 * u);
        diamond(ax(231), ay(top + 11), 6 * u, on ? INK : known ? CYAN : FADE(GREY, 90));
        left_text(23, 244, top + 11, on ? INK : known ? WHITE : FADE(GREY, 150), known ? pero_notes[i].title : "- - - - - -");
    }
    const int known = st->notes >> selected & 1;
    text_spaced(36 * u, ax(582), ay(252) - 18 * u, 2 * u, known ? ORANGE : GREY, known ? pero_notes[selected].title : "Undiscovered");
    line(ax(582), ay(281), ax(1106), ay(281), FADE(CYAN, 130), 1.5f * u);
    paragraph(ax(582), ay(304), (1106 - 582) * (1920.0f / 1344.0f) * u, 30 * u, 48 * u, known ? WHITE : GREY,
              known ? pero_notes[selected].text : "Visit this area to add its record to the archive.");
    char s[48];
    snprintf(s, sizeof s, "Archive  %d / %d", open, PERO_NOTES);
    right_text(24, 1108, 604, CYAN, s);
}

static void settings_art(int selected) {
    /* top of the option boxes, 31 high. We draw the Fog icon ourselves: that slot had a palette icon */
    static const float row_y[ROWS] = {229, 282, 335.5f, 388.5f, 441.5f, 495, 548};
    static const float two[2][2] = {{537, 815}, {823, 1101}};
    static const float three[3][2] = {{537, 720}, {727, 911}, {918, 1101}};
    static const float four[4][2] = {{537, 672}, {680, 815}, {822, 958}, {965, 1101}};
    int chosen[ROWS] = {0};
    pero_menu_values(chosen);
    for (int i = 0; i < ROWS; i++) {
        const int on = i == selected;
        const float top = row_y[i] - 7, bottom = row_y[i] + 37, mid = row_y[i] + 15.5f;
        const float(*box)[2] = count[i] == 4 ? four : count[i] == 3 ? three : two;
        if (on) {
            gradient(ax(212), ay(top + 2), ax(1131), ay(bottom - 2), FADE(ORANGE, 70), FADE(ORANGE, 12), FADE(ORANGE, 12),
                     FADE(ORANGE, 70));
            frame(ax(210), ay(top), ax(1133), ay(bottom), ORANGE, 5 * u, 2.5f * u);
            triangle(ax(514), ay(mid), ax(526), ay(mid - 9), ax(526), ay(mid + 9), ORANGE);
            triangle(ax(1122), ay(mid), ax(1110), ay(mid - 9), ax(1110), ay(mid + 9), ORANGE);
        }
        if (i == 4) {
            for (int k = -1; k <= 1; k++) /* fog icon: three lines */
                line(ax(228 + (k ? 0 : 4)), ay(mid + 7 * k), ax(248 + (k ? 0 : 4)), ay(mid + 7 * k), FADE(ORANGE, 210), 3 * u);
        }
        left_text(32, 264, mid, on ? WHITE : GREY, names[i]);
        for (int j = 0; j < count[i] && j < 4; j++) {
            const int pick = j == chosen[i];
            if (pick) fill(ax(box[j][0] + 2), ay(row_y[i] + 2), ax(box[j][1] - 2), ay(row_y[i] + 29), on ? ORANGE : FADE(CYAN, 90), 4 * u);
            mid_text(26, (box[j][0] + box[j][1]) / 2, mid, pick ? (on ? INK : WHITE) : GREY, choices[i][j]);
        }
    }
    mid_text(26, 671.5f, 650, FADE(CYAN, 230), help[selected]);
}

void pero_menu_draw(uint32_t screen_w, uint32_t screen_h, int tab, int selected, int stats_status, const PeroStats *stats,
                    int radar_status, const PeroRadar *radar, int note) {
    list = _ZN5ImGui21GetForegroundDrawListEv();
    u = screen_h / 1080.0f;
    const float pw = 1440 * u, ph = 1000 * u, x = (screen_w - pw) / 2, y = (screen_h - ph) / 2;
    const double t = _ZN5ImGui7GetTimeEv() / 1.6;
    float glow = (float)(t - (long long)t) * 2.0f; /* 0..2 */
    if (glow > 1.0f) glow = 2.0f - glow;           /* up and down */

    fill(0, 0, (float)screen_w, (float)screen_h, RGBA(2, 6, 14, 150), 0);
    void *const art = art_texture();
    if (art) {
        const int page = tab < 0 ? 0 : tab > 3 ? 3 : tab;
        art_header(art, screen_w, page);
        art_footer(page);
        if (page == 3) settings_art(selected);
        else if (page == 1 && radar_status == 1) radar_art(radar);
        else if (page != 1 && stats_status == 1) page == 0 ? stats_art(stats) : notes_art(stats, note);
        else
            mid_text(32, 671.5f, 440, GREY,
                     page == 0   ? "Load a save to see your records"
                     : page == 2 ? "Load a save to open the archive"
                     : radar_status == -1 ? "Waiting for Link..."
                     : radar_status == -2 ? "Load a save to use the radar"
                                          : "No coordinate table in this build");
        return;
    }
    for (int i = 5; i >= 1; i--)
        frame(x - i * 4 * u, y - i * 4 * u, x + pw + i * 4 * u, y + ph + i * 4 * u, FADE(CYAN, 44 - i * 7), 6 * u, 4 * u);
    gradient(x, y, x + pw, y + ph, RGBA(14, 30, 50, 246), RGBA(10, 22, 40, 246), RGBA(4, 8, 16, 250), RGBA(6, 12, 22, 250));
    terrain(x + 12 * u, y + 12 * u, x + pw - 12 * u, y + ph - 12 * u);
    frame(x, y, x + pw, y + ph, BRONZE, 0, 3 * u);
    frame(x + 10 * u, y + 10 * u, x + pw - 10 * u, y + ph - 10 * u, FADE(CYAN, 70), 0, 1.5f * u);
    corner(x, y, 1, 1), corner(x + pw, y, -1, 1), corner(x, y + ph, 1, -1), corner(x + pw, y + ph, -1, -1);

    /* title */
    emblem(x + 104 * u, y + 88 * u, glow);
    text_spaced(54 * u, x + 182 * u, y + 44 * u, 8 * u, WHITE, "ZELDA NOTES");
    text_spaced(26 * u, x + 184 * u, y + 108 * u, 4 * u, ORANGE, "Sheikah Slate Companion");

    /* tab bar, with L1 and R1 at the ends */
    static const char *const tabs[4] = {"STATS", "RADAR", "NOTES", "SETTINGS"};
    const float ty = y + 162 * u, tx = x + 150 * u, tw = (pw - 300 * u) / 4;
    for (int i = 0; i < 4; i++) {
        const float a = tx + i * tw, b = a + tw - 10 * u;
        if (i == tab) fill(a, ty, b, ty + 60 * u, ORANGE, 8 * u);
        else frame(a, ty, b, ty + 60 * u, FADE(CYAN, 70), 8 * u, 1.5f * u);
        text_centre(30 * u, (a + b) / 2, ty + 15 * u, i == tab ? INK : GREY, tabs[i]);
    }
    for (int side = 0; side < 2; side++) {
        const float a = side ? x + pw - 134 * u : x + 54 * u;
        frame(a, ty + 8 * u, a + 80 * u, ty + 52 * u, FADE(WHITE, 140), 10 * u, 2 * u);
        text_centre(26 * u, a + 40 * u, ty + 17 * u, WHITE, side ? "R1" : "L1");
    }
    const float middle = x + pw / 2, rule = y + 244 * u;
    gradient(x + 40 * u, rule, middle, rule + 2 * u, FADE(CYAN, 0), CYAN, CYAN, FADE(CYAN, 0));
    gradient(middle, rule, x + pw - 40 * u, rule + 2 * u, CYAN, FADE(CYAN, 0), FADE(CYAN, 0), CYAN);
    diamond(middle, rule + 1 * u, 11 * u, CYAN);
    diamond(middle, rule + 1 * u, 5 * u, INK);

    const float cx = x + 60 * u, cy = y + 276 * u, cw = pw - 120 * u;
    if (tab == 0) stats_page(cx, cy, cw, stats_status, stats);
    else if (tab == 1) radar_page(cx, cy, cw, radar_status, radar);
    else if (tab == 2) notes_page(cx, cy, cw, stats_status, stats, note);
    else settings_page(cx, cy, cw, selected, glow);

    line(x + 40 * u, y + ph - 88 * u, x + pw - 40 * u, y + ph - 88 * u, FADE(BRONZE, 150), 1.5f * u);

    /* button hints: the D-pad and O are drawn by us */
    const float fy = y + ph - 48 * u;
    float fx = x + 66 * u;
    if (tab >= 2) {
        fill(fx - 6 * u, fy - 18 * u, fx + 6 * u, fy + 18 * u, GREY, 2 * u);
        fill(fx - 18 * u, fy - 6 * u, fx + 18 * u, fy + 6 * u, GREY, 2 * u);
        text(26 * u, fx + 30 * u, fy - 13 * u, GREY, tab == 2 ? "Select note" : "Select / change");
        fx += 298 * u;
    }
    ring(fx, fy, 17 * u, RGBA(240, 110, 110, 255), 3 * u);
    ring(fx, fy, 8 * u, RGBA(240, 110, 110, 255), 3 * u);
    text(26 * u, fx + 28 * u, fy - 13 * u, GREY, "Close");
    static const char saved[] = "L1 / R1 change tab  |  L3+R3 opens this any time";
    text(24 * u, x + pw - 44 * u - text_width(24 * u, saved), fy - 12 * u, FADE(GREY, 200), saved);
}
