/* Shrine/Korok radar data: radar_hle.c reads it from game memory, menu_draw_hle.c draws it. No hos.h, so it can be previewed on a Mac. */
#pragma once

enum { PERO_RADAR_NEAR = 12, PERO_RADAR_LIST = 5, PERO_RADAR_HUD = 3 }; /* 12 sonar dots, 5 in the tab list, 3 on the HUD */
typedef struct {
    float metres, bearing; /* bearing in radians: 0 = in front of Link, clockwise (PI/2 = right) */
    int shrine;            /* dungeon number; -1 = Korok */
    const char *name;      /* Shrine name without "Shrine"; NULL for a Korok */
} PeroRadarItem;

typedef struct {
    float x, z; /* Link's position in the world (MainField) */
    int shrine_done, shrine_total, korok_done, korok_total;
    int shrines, koroks; /* number of valid items in the arrays below */
    PeroRadarItem shrine[PERO_RADAR_NEAR], korok[PERO_RADAR_NEAR];
} PeroRadar;

/* Hidden statistics for the Stats tab. -1 = that flag was not found */
typedef struct {
    int score;    /* the hidden "XP" that raises enemy levels: sum of (kills, up to 10) x points of each type */
    int playtime; /* seconds */
    int visited, places, pictures, picture_total, mon;
    int relic[4]; /* Gerudo, Goron, Rito, Zora: 0 not yet, 1 owned, 2 DLC version */
    int shrine_done, shrine_total, korok_done, korok_total, hinox, talus, molduga;
    unsigned notes; /* bit n = note n (notes_text.h) is unlocked */
} PeroStats;

/* 1 = ready, -2 = game flags not ready yet */
int pero_stats_read(PeroStats *out);

/* 1 = ready, -1 = Link not found yet, -2 = game flags not ready yet, -3 = no coordinate table */
int pero_radar_read(PeroRadar *out);
