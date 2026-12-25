/* The small app the PS5 stores install. There is no game code here: it shows how to build the game from your own copy.
   The build has the same title ID, so copying it to the console replaces this app.

   The pictures are drawn by scripts/store_screen.py and turned into raw pixels by scripts/store_zip.py. */
#include "platform/log.h"
#include "platform/screen.h"
#include "runtime/app_name.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int sceKernelUsleep(unsigned int microseconds);

enum { STATUS_X = 120, STATUS_Y = 868, STATUS_WIDTH = 1680, STATUS_HEIGHT = 84 }; /* as in scripts/store_screen.py */

static uint32_t *load(const char *name, size_t pixels) {
    char path[64];
    snprintf(path, sizeof path, "/app0/%s.raw", name);
    uint32_t *data = malloc(pixels * 4);
    FILE *file = fopen(path, "rb");
    const size_t got = data && file ? fread(data, 4, pixels, file) : 0;
    if (file) fclose(file);
    if (got == pixels) return data;
    po_log("could not read %s", path);
    free(data);
    return NULL;
}

/* Is there a game dump where the game will look for it? */
static int have_dump(void) {
    DIR *folder = opendir(APP_DIR);
    if (!folder) return 0;
    int found = 0;
    for (struct dirent *entry; !found && (entry = readdir(folder));) {
        const size_t length = strlen(entry->d_name);
        found = length > 4 && !strcasecmp(entry->d_name + length - 4, ".nup");
    }
    closedir(folder);
    return found;
}

int main(void) {
    const char *step = "";
    uint32_t *screen = load("screen", SCREEN_WIDTH * SCREEN_HEIGHT);
    uint32_t *status[2] = {load("missing", STATUS_WIDTH * STATUS_HEIGHT), load("found", STATUS_WIDTH * STATUS_HEIGHT)};
    const int error = screen && status[0] && status[1] ? screen_open(&step) : -1;
    if (error) {
        po_log("no picture: %s %#x", step, (unsigned)error);
        po_notify("Wild2Recomp: build the game from your own copy first. See github.com/MochiKernel/Wild2Recomp");
    }
    /* Do not exit on our own: close with the PS button > Close Game. */
    for (int shown = -1;; sceKernelUsleep(2 * 1000 * 1000)) {
        const int found = have_dump();
        if (error || found == shown) continue;
        for (int y = 0; y < STATUS_HEIGHT; y++)
            memcpy(screen + (size_t)(STATUS_Y + y) * SCREEN_WIDTH + STATUS_X, status[found] + (size_t)y * STATUS_WIDTH, STATUS_WIDTH * 4);
        const int result = screen_show(screen);
        po_log("game dump in " APP_DIR ": %s; shown: %#x", found ? "yes" : "no", (unsigned)result);
        shown = found;
    }
}
