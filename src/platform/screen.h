#pragma once
#include <stdint.h>

#define SCREEN_WIDTH 1920
#define SCREEN_HEIGHT 1080

/* Opens the display. 0, or the system's error code; *step then names the call that failed. */
int screen_open(const char **step);
/* Shows SCREEN_WIDTH x SCREEN_HEIGHT pixels, one uint32_t each: red in the lowest byte, then green, blue, alpha. */
int screen_show(const uint32_t *pixels);
