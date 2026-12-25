/* Extra options: weapon durability, stamina, cooldowns, fog and FPS cap.

   Saved in user/wild2recomp.cfg (next to the save folder) and read again every second, so it can be edited while playing:
       durability=2        1, 2, 4, or unbreakable
       stamina=infinite    infinite or normal
       rune=instant        instant or normal (bomb and Stasis cooldown)
       champion=fast       normal, fast (4x), or instant (Revali, Daruk, Urbosa, Mipha)
       video=on            on = cutscene videos play, off = skipped (video_hle.c)
       target_fps=60       30 = cap at 30, 60 = whatever the game asks for
       radar=on            HUD with the nearest Shrine/Korok in the corner (radar_hle.c)

   They can also be changed in game: L3 + R3 (menu_hle.c).

   Hooks are installed by scripts/splice.py:
   - pero_life_before / pero_life_after: either side of the function that lowers a weapon's life (f_80448a94). We shrink
     the amount lost, then the game syncs it to the inventory itself.
   - pero_stamina: at the entry of the function that drains Link's stamina (f_809a4de8); s0 = the amount to drain. */
#include "hos.h"
#include <pthread.h>
#include "app_name.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern const char *hos_user_dir; /* nn_fs.c: user folder (saves are in user/save) */

typedef struct {
    int durability; /* 1, 2, 4; 0 = unbreakable */
    int stamina;    /* 1 = never runs out */
    int video;      /* 1 = play cutscene videos */
    int fps;        /* 30 or 60 */
    int rune;       /* 1 = instant rune cooldown */
    int champion;   /* 0 normal, 1 fast, 2 instant */
    int radar;      /* 1 = Shrine/Korok radar HUD */
    int fog;        /* 0 original, 1 light, 2 off (fog_hle.c, needs a restart) */
} PeroConfig;

static volatile PeroConfig pero_config = {1, 0, 0, 60, 0, 0, 0, 0};
static const char *const fog_names[3] = {"normal", "light", "off"};
static const char *const champion_names[3] = {"normal", "fast", "instant"};
void pero_cooldown_apply(int rune, int champion); /* cooldown_hle.c */
/* the menu (input thread) and config_thread both read/write the file: one lock */
static pthread_mutex_t config_lock = PTHREAD_MUTEX_INITIALIZER;
void pero_fps_apply(void); /* menu_hle.c */

static void config_path(char *path, size_t size, const char *suffix) {
    snprintf(path, size, "%s/" APP_NAME ".cfg%s", hos_user_dir, suffix);
    for (char *p = path; *p; p++)
        if (*p == '\\') *p = '/';
}

/* write to .tmp first, then rename: if the game dies halfway the old file is intact */
static void save_config(void) {
    char path[512], tmp[520];
    config_path(path, sizeof path, "");
    config_path(tmp, sizeof tmp, ".tmp");
    FILE *f = fopen(tmp, "w");
    if (!f) {
        hos_log("wild2: config could not be saved");
        return;
    }
    char durability[16];
    if (pero_config.durability) snprintf(durability, sizeof durability, "%d", pero_config.durability);
    else snprintf(durability, sizeof durability, "unbreakable");
    fprintf(f, "durability=%s\nstamina=%s\nvideo=%s\ntarget_fps=%d\nrune=%s\nchampion=%s\nradar=%s\nfog=%s\n", durability,
            pero_config.stamina ? "infinite" : "normal", pero_config.video ? "on" : "off", pero_config.fps,
            pero_config.rune ? "instant" : "normal", champion_names[pero_config.champion], pero_config.radar ? "on" : "off", fog_names[pero_config.fog]);
    if (fclose(f) || (rename(tmp, path) && (remove(path), rename(tmp, path)))) hos_log("wild2: config could not be saved");
}

static void load_config(void) {
    char path[512], line[96];
    config_path(path, sizeof path, "");
    FILE *f = fopen(path, "r");
    if (!f) {
        /* does not exist yet: write the defaults so it is easy to edit */
        if ((f = fopen(path, "w"))) {
            fputs("durability=1\nstamina=normal\n", f);
            fclose(f);
        }
        return;
    }
    PeroConfig next = {1, 0, 0, 60, 0, 0, 0, 0};
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "durability=", 11)) {
            const int v = atoi(line + 11);
            next.durability = !strcmp(line + 11, "unbreakable") ? 0 : v == 2 || v == 4 ? v : 1;
        } else if (!strncmp(line, "stamina=", 8)) {
            next.stamina = !strcmp(line + 8, "infinite");
        } else if (!strncmp(line, "target_fps=", 11)) {
            next.fps = atoi(line + 11) == 30 ? 30 : 60;
        } else if (!strncmp(line, "rune=", 5)) {
            next.rune = !strcmp(line + 5, "instant");
        } else if (!strncmp(line, "champion=", 9)) {
            for (int i = 0; i < 3; i++)
                if (!strcmp(line + 9, champion_names[i])) next.champion = i;
        } else if (!strncmp(line, "fog=", 4)) {
            for (int i = 0; i < 3; i++)
                if (!strcmp(line + 4, fog_names[i])) next.fog = i;
        } else if (!strncmp(line, "radar=", 6)) {
            next.radar = !strcmp(line + 6, "on");
        } else if (!strncmp(line, "video=", 6)) {
            next.video = !strcmp(line + 6, "on");
        }
    }
    fclose(f);
    static int told;
    if (!told || memcmp(&next, (const void *)&pero_config, sizeof next))
        hos_log("wild2: settings: durability=%d (0 = unbreakable) stamina=%s rune=%s champion=%s fog=%s fps=%d radar=%s video=%s",
                next.durability, next.stamina ? "infinite" : "normal", next.rune ? "instant" : "normal",
                champion_names[next.champion], fog_names[next.fog], next.fps, next.radar ? "on" : "off", next.video ? "on" : "off");
    told = 1;
    pero_config.durability = next.durability, pero_config.stamina = next.stamina, pero_config.video = next.video;
    pero_config.rune = next.rune, pero_config.champion = next.champion, pero_config.radar = next.radar, pero_config.fog = next.fog;
    const int fps_changed = pero_config.fps != next.fps;
    pero_config.fps = next.fps;
    if (fps_changed) pero_fps_apply();
}

void pero_trophy_tick(void); /* trophy_hle.c */
void pero_trigger_tick(void); /* rumble_hle.c */
void pero_haptic_tick(void);  /* haptic_hle.c */
void pero_haptic_hit(void);
void pero_haptic_stamina(float now, float max);

static void *config_thread(void *unused) {
    (void)unused;
    sleep(5); /* let the constructors finish first */
    for (;;) {
        pthread_mutex_lock(&config_lock);
        load_config();
        pthread_mutex_unlock(&config_lock);
        pero_cooldown_apply(pero_config.rune, pero_config.champion);
        pero_trophy_tick();
        pero_trigger_tick();
        pero_haptic_tick();
        sleep(1);
    }
    return NULL;
}

static void start_once(void) {
    pthread_t t;
    load_config();
    if (!pthread_create(&t, NULL, config_thread, NULL)) pthread_detach(t);
}

static pthread_once_t started = PTHREAD_ONCE_INIT;

/* ---- for menu_hle.c ---- */
/* rows in menu order: 0 durability, 1 stamina, 2 rune, 3 champion, 4 fog, 5 fps, 6 radar. chosen = the active option */
void pero_menu_values(int *chosen) {
    pthread_once(&started, start_once);
    const int d = pero_config.durability;
    chosen[0] = d == 1 ? 0 : d == 2 ? 1 : d == 4 ? 2 : 3;
    chosen[1] = pero_config.stamina ? 1 : 0;
    chosen[2] = pero_config.rune ? 1 : 0;
    chosen[3] = pero_config.champion;
    chosen[4] = pero_config.fog;
    chosen[5] = pero_config.fps == 30 ? 0 : 1;
    chosen[6] = pero_config.radar;
}

int pero_fog_level(void) {
    pthread_once(&started, start_once);
    return pero_config.fog;
}

int pero_radar_on(void) {
    pthread_once(&started, start_once);
    return pero_config.radar;
}

/* step is -1 or 1 */
void pero_menu_change(int row, int step) {
    static const int levels[4] = {1, 2, 4, 0};
    pthread_once(&started, start_once);
    pthread_mutex_lock(&config_lock);
    if (row == 0) {
        int i = 0;
        while (i < 3 && levels[i] != pero_config.durability) i++;
        pero_config.durability = levels[(i + 4 + step) % 4];
    } else if (row == 1) {
        pero_config.stamina = !pero_config.stamina;
    } else if (row == 2) {
        pero_config.rune = !pero_config.rune;
    } else if (row == 3) {
        pero_config.champion = (pero_config.champion + 3 + step) % 3;
    } else if (row == 4) {
        pero_config.fog = (pero_config.fog + 3 + step) % 3;
    } else if (row == 5) {
        pero_config.fps = pero_config.fps == 30 ? 60 : 30;
        pero_fps_apply();
    } else if (row == 6) {
        pero_config.radar = !pero_config.radar;
    }
    save_config();
    pthread_mutex_unlock(&config_lock);
}

int pero_fps_cap30(void) { return pero_config.fps == 30; }

/* asked by event_hle.c and movie_hle.c before skipping a video */
int pero_video_on(void) {
    pthread_once(&started, start_once);
    return pero_config.video;
}

/* Actors are updated by several game threads, so the "before" value is kept per Ctx (one per thread). */
static struct {
    Ctx *owner;
    uint64_t life_at;
    int32_t before;
} lives[32];

static int life_slot(Ctx *c) {
    for (int i = 0; i < 32; i++) {
        Ctx *none = NULL;
        if (lives[i].owner == c || __atomic_compare_exchange_n(&lives[i].owner, &none, c, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
            return i;
    }
    return -1;
}

/* just before the call: x1 = pointer to the weapon's life (s32) */
void pero_life_before(Ctx *c) {
    pthread_once(&started, start_once);
    const int i = life_slot(c);
    if (i < 0) return;
    lives[i].life_at = 0;
    if (!ARG(1) || !hos_guest_range(ARG(1), 4)) return;
    lives[i].life_at = ARG(1);
    memcpy(&lives[i].before, GP(ARG(1)), 4);
}

/* just after the call. Do not touch x0: it is the game function's answer. */
void pero_life_after(Ctx *c) {
    const int i = life_slot(c), mult = pero_config.durability;
    if (i < 0 || !lives[i].life_at) return;
    int32_t now;
    memcpy(&now, GP(lives[i].life_at), 4);
    const int32_t lost = lives[i].before - now;
    if (lost <= 0) return;
    pero_haptic_hit(); /* the weapon hit something */
    static int hits;
    if (hits < 10) hits++, hos_log("wild2: haptic hit (life %d -> %d)", lives[i].before, now);
    if (mult == 1) return;
    const int32_t keep = mult ? lives[i].before - (lost + mult - 1) / mult : lives[i].before;
    memcpy(GP(lives[i].life_at), &keep, 4);
    static int logged;
    if (logged < 20) {
        logged++;
        hos_log("wild2: durability %d -> %d (game wanted %d)", lives[i].before, keep, now);
    }
}

/* f_809a4ef8, just before the game stores the new stamina: s0 = new value, x0 = the object that stores it.
   Full stamina = *(*(x0 + 96) + 6276), the same as the game itself reads (f_80981be4). */
void pero_stamina_set(Ctx *c) {
    uint64_t holder;
    float now, max;
    memcpy(&now, &c->vreg[0][0], 4);
    if (!ARG(0) || !hos_guest_range(ARG(0) + 96, 8)) return;
    memcpy(&holder, GP(ARG(0) + 96), 8);
    if (!holder || !hos_guest_range(holder + 6276, 4)) return;
    memcpy(&max, GP(holder + 6276), 4);
    pero_haptic_stamina(now, max);
}

/* s0 > 0 = stamina to drain, s0 < 0 = given back. We only drop the part being drained. */
void pero_stamina(Ctx *c) {
    pthread_once(&started, start_once);
    float amount;
    memcpy(&amount, &c->vreg[0][0], 4);
    if (!pero_config.stamina) return;
    if (!(amount > 0.0f)) return;
    amount = 0.0f;
    memcpy(&c->vreg[0][0], &amount, 4);
    static int logged;
    if (logged < 5) {
        logged++;
        hos_log("wild2: stamina not drained");
    }
}
