/* Our own trophies: a PS5 notification popup for each achievement (listed in TROPHY.md).

   Game code is not touched: we read the save file (user/save/<id>/<0-5>/game_data.sav) when it changes. The file is pairs of
   {CRC32(flag name), value}, 8 bytes each, from offset 12. Unlocked trophies are kept in user/wild2recomp_trophy.txt.
   The first time (no such file yet) everything already achieved is recorded silently, without popups.

   pero_trophy_tick() is called once a second by the config thread (config_hle.c). */
#include "app_name.h"
#include "hos.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

extern const char *hos_user_dir;
int sceKernelSendNotificationRequest(int device, const void *request, size_t size, int blocking);

#define COUNT 35
#define SLOTS 24 /* 6 slots x up to 4 users */

static const char *const titles[COUNT] = {
    "Off the Plateau", "Meeting Impa", "Free Vah Ruta", "Free Vah Rudania", "Free Vah Medoh", "Free Vah Naboris",
    "Four Champions", "Legendary Blade", "Calamity Ended", "First Shrine", "Trial Complete", "Wanderer",
    "Halfway There", "All Shrines", "First Climb", "Full Map", "First Memory", "Remembering", "All Memories",
    "Yahaha!", "Korok Friend", "Korok Hunter", "Bag Full", "900 Seeds", "First Fairy", "Four Fairies", "Ten Hearts",
    "Twenty Hearts", "Deep Breath", "Hylian Shield", "Rupee Rich", "Champions' Ballad", "Perfect Sword", "First Ride",
    "Hero of Hyrule"};

static void notify(const char *text) {
    static struct {
        char unused[45];
        char message[3075];
    } request;
    memset(&request, 0, sizeof request);
    snprintf(request.message, sizeof request.message, "%s", text);
    const int r = sceKernelSendNotificationRequest(0, &request, sizeof request, 0);
    hos_log("wild2: trophy notification \"%s\" (%#x)", text, (unsigned)r);
}

static uint32_t crc32_of(const char *s) {
    uint32_t c = 0xffffffffu;
    while (*s) {
        c ^= (uint8_t)*s++;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xedb88320u & -(c & 1));
    }
    return ~c;
}

/* the save being read */
static const uint8_t *save;
static size_t save_size;

static uint32_t flag(const char *name) {
    const uint32_t key = crc32_of(name);
    for (size_t at = 12; at + 8 <= save_size; at += 8) {
        uint32_t k;
        memcpy(&k, save + at, 4);
        if (k == key) {
            uint32_t v;
            memcpy(&v, save + at + 4, 4);
            return v;
        }
    }
    return 0;
}

static float flag_float(const char *name) {
    const uint32_t v = flag(name);
    float f;
    memcpy(&f, &v, 4);
    return f;
}

static int count_set(const char *format, int first, int last) {
    int n = 0;
    char name[48];
    for (int i = first; i <= last; i++) {
        snprintf(name, sizeof name, format, i);
        n += flag(name) != 0;
    }
    return n;
}

/* bit i = trophy number i+1 is achieved in this save (35 is worked out later) */
static uint64_t achieved(void) {
    uint64_t got = 0;
#define GOT(number, condition) \
    if (condition) got |= 1ull << ((number) - 1)
    GOT(1, flag("IsGet_PlayerStole2"));
    GOT(2, flag("Find_Impa_Finish"));
    const uint32_t water = flag("Clear_RemainsWater"), fire = flag("Clear_RemainsFire"),
                   wind = flag("Clear_RemainsWind"), electric = flag("Clear_RemainsElectric");
    GOT(3, water);
    GOT(4, fire);
    GOT(5, wind);
    GOT(6, electric);
    GOT(7, water && fire && wind && electric);
    GOT(8, flag("IsGet_Weapon_Sword_070"));
    GOT(9, flag("GanonQuest_Finished"));
    const int shrines = count_set("Clear_Dungeon%03d", 0, 119);
    GOT(10, shrines >= 1);
    GOT(11, shrines >= 4);
    GOT(12, shrines >= 30);
    GOT(13, shrines >= 60);
    GOT(14, shrines >= 120);
    const int towers = count_set("MapTower_%02d", 1, 15);
    GOT(15, towers >= 1);
    GOT(16, towers >= 15);
    int memories = 0;
    for (int i = 126; i <= 138; i++) {
        char name[48];
        snprintf(name, sizeof name, "IsPlayed_Demo%d_0", i);
        memories += flag(name) != 0;
    }
    GOT(17, memories >= 1);
    GOT(18, memories >= 6);
    GOT(19, memories >= 13);
    const int koroks = (int)flag("HiddenKorok_Number");
    GOT(20, koroks >= 1);
    GOT(21, koroks >= 30);
    GOT(22, koroks >= 100);
    GOT(23, koroks >= 441);
    GOT(24, koroks >= 900);
    const int fairies = count_set("GreatFairy%d_Talk", 1, 4);
    GOT(25, fairies >= 1);
    GOT(26, fairies >= 4);
    const int quarters = (int)flag("MaxHartValue"); /* 4 = one heart */
    GOT(27, quarters >= 40);
    GOT(28, quarters >= 80);
    GOT(29, flag_float("StaminaMax") >= 3000.0f);
    GOT(30, flag("IsGet_Weapon_Shield_030"));
    GOT(31, (int)flag("CurrentRupee") >= 10000);
    GOT(32, flag("BalladOfHeroes_Finish"));
    GOT(33, flag("Open_MasterSword_FullPower"));
    GOT(34, flag("IsGet_Obj_Motorcycle"));
#undef GOT
    return got;
}

static uint64_t unlocked;

static void list_path(char *out, size_t cap) { snprintf(out, cap, "%s/" APP_NAME "_trophy.txt", hos_user_dir); }

static void store(void) {
    char path[512];
    list_path(path, sizeof path);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < COUNT; i++)
        if (unlocked >> i & 1) fprintf(f, "%d %s\n", i + 1, titles[i]);
    fclose(f);
}

/* 1 = the list already exists */
static int restore(void) {
    char path[512], line[128];
    list_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        const int n = atoi(line);
        if (n >= 1 && n <= COUNT) unlocked |= 1ull << (n - 1);
    }
    fclose(f);
    return 1;
}

/* saves changed since last time: combine what they have achieved */
static uint64_t scan(void) {
    static struct {
        char path[512];
        time_t changed;
    } seen[SLOTS];
    static int known;
    static uint8_t data[2 * 1024 * 1024];
    uint64_t got = 0;
    char root[512];
    snprintf(root, sizeof root, "%s/save", hos_user_dir);
    for (char *p = root; *p; p++)
        if (*p == '\\') *p = '/';
    DIR *dir = opendir(root);
    if (!dir) return 0;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (entry->d_name[0] == '.') continue;
        for (int slot = 0; slot < 6; slot++) {
            char path[512];
            struct stat st;
            snprintf(path, sizeof path, "%s/%.64s/%d/game_data.sav", root, entry->d_name, slot);
            if (stat(path, &st) || st.st_size < 12 || (size_t)st.st_size > sizeof data) continue;
            if (time(NULL) - st.st_mtime < 3) continue; /* the game may be writing it */
            int i = 0;
            while (i < known && strcmp(seen[i].path, path)) i++;
            if (i == SLOTS || (i < known && seen[i].changed == st.st_mtime)) continue;
            FILE *f = fopen(path, "rb");
            if (!f) continue;
            save_size = fread(data, 1, sizeof data, f);
            fclose(f);
            save = data;
            uint32_t marker = 0;
            if (save_size >= 12) memcpy(&marker, data + 4, 4);
            if (marker != 0xffffffffu) continue;
            if (i == known) snprintf(seen[known++].path, sizeof seen[0].path, "%s", path);
            seen[i].changed = st.st_mtime;
            got |= achieved();
        }
    }
    closedir(dir);
    return got;
}

void pero_trophy_tick(void) {
    static int tick, loaded, listed;
    if (tick++ % 5) return; /* every 5 seconds */
    if (!loaded) listed = restore(), loaded = 1;
    uint64_t fresh = scan() & ~unlocked;
    if (!listed) {
        unlocked |= fresh;
        /* 35 = every trophy that needs no DLC (1 to 31) */
        if ((unlocked & 0x7fffffffull) == 0x7fffffffull) unlocked |= 1ull << 34;
        store();
        listed = 1;
        char text[96];
        int n = 0;
        for (int i = 0; i < COUNT; i++) n += unlocked >> i & 1;
        snprintf(text, sizeof text, "Wild2Recomp trophies on: %d/%d unlocked", n, COUNT);
        notify(text);
        return;
    }
    if (!fresh) return;
    if (((unlocked | fresh) & 0x7fffffffull) == 0x7fffffffull && !(unlocked >> 34 & 1)) fresh |= 1ull << 34;
    unlocked |= fresh;
    store();
    for (int i = 0; i < COUNT; i++)
        if (fresh >> i & 1) {
            char text[96];
            snprintf(text, sizeof text, "Trophy unlocked: %s", titles[i]);
            notify(text);
            sleep(2);
        }
}
