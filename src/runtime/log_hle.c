/* log.txt for bug reports: everything the game and the kit write to standard error.

   /data/wild2recomp/log.txt        this session
   /data/wild2recomp/log.old.txt    the earlier part of this session, once log.txt has reached LOG_MAX
   /data/wild2recomp/log.prev.txt   the session before, so starting the game again after a crash does not lose its log

   One file write can take about 60 ms on the console, so no game thread ever touches the file:
   - every stderr line already goes through a pipe to one reader thread, which passes it on to klog. We replace that reader
     (scripts/runtime_patch.py renames ps5_klog_capture_stderr) and also copy the line into a buffer in memory;
   - a second thread writes the buffer to the file once a second.
   When the crash handler reports a signal, the buffer is written at once, because the process is about to end. */
#include "app_name.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define VERSION "0.1.2-beta"
#ifndef LOG_DIR
#define LOG_DIR APP_DIR
#endif
#ifndef LOG_MAX
#define LOG_MAX (4 << 20) /* bytes per file */
#endif
#define BUFFER (1 << 20) /* more than a second of the busiest log seen so far */

extern const char *hos_user_dir; /* nn_fs.c: the folder for saves and settings */
int sceKernelDebugOutText(int channel, const char *text);
struct sw_version { size_t size; char text[0x1c]; uint32_t version; };
int32_t sceKernelGetSystemSwVersion(struct sw_version *version);

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;       /* buffer, used, lost */
static pthread_mutex_t file_lock = PTHREAD_MUTEX_INITIALIZER;  /* file, written; taken before `lock` */
static char buffer[BUFFER], out[BUFFER];
static size_t used;
static unsigned lost; /* lines dropped because the buffer was full */
static int file = -1;
static size_t written;
static char prefix[32];
static int pipe_end = -1;
static struct timespec begin;

/* Never wait forever: a crash handler may run on a thread that holds the lock. */
static int lock_soon(pthread_mutex_t *m) {
    for (int i = 0; i < 100; i++) {
        if (!pthread_mutex_trylock(m)) return 1;
        usleep(1000);
    }
    return 0;
}

static void add(const char *line, size_t n) {
    char stamp[24];
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    const long ms = (now.tv_sec - begin.tv_sec) * 1000L + (now.tv_nsec - begin.tv_nsec) / 1000000L;
    const size_t s = (size_t)snprintf(stamp, sizeof stamp, "%6ld.%03ld ", ms / 1000, ms % 1000);
    if (!lock_soon(&lock)) return;
    if (used + s + n + 1 > sizeof buffer) lost++;
    else {
        memcpy(buffer + used, stamp, s);
        memcpy(buffer + used + s, line, n);
        used += s + n;
        buffer[used++] = '\n';
    }
    pthread_mutex_unlock(&lock);
}

static void put(const char *text, size_t n) {
    while (n) {
        const ssize_t k = write(file, text, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return; /* disk full: keep playing without a log */
        text += k, n -= (size_t)k, written += (size_t)k;
    }
}

static void flush(void) {
    if (!lock_soon(&file_lock)) return;
    if (lock_soon(&lock)) {
        const size_t n = used;
        const unsigned missing = lost;
        memcpy(out, buffer, n);
        used = 0, lost = 0;
        pthread_mutex_unlock(&lock);
        if (file >= 0 && n) {
            if (written && written + n > LOG_MAX) {
                close(file);
                rename(LOG_DIR "/log.txt", LOG_DIR "/log.old.txt");
                file = open(LOG_DIR "/log.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
                written = 0;
                static const char note[] = "(continued from log.old.txt)\n";
                if (file >= 0) put(note, sizeof note - 1);
            }
            if (file >= 0) put(out, n);
        }
        if (file >= 0 && missing) {
            char note[64];
            put(note, (size_t)snprintf(note, sizeof note, "(%u lines lost: buffer full)\n", missing));
        }
    }
    pthread_mutex_unlock(&file_lock);
}

static void *writer(void *unused) {
    (void)unused;
    for (;;) {
        for (int i = 0; i < 10; i++) { /* once a second, earlier when the buffer fills up */
            usleep(100000);
            pthread_mutex_lock(&lock);
            const int full = used > BUFFER / 4;
            pthread_mutex_unlock(&lock);
            if (full) break;
        }
        flush();
    }
    return NULL;
}

/* The log is made to be posted in public, so the console's local user number does not go into the file. */
static size_t hide_user(char *line, size_t n) {
    static const char before[] = "opened for user ";
    const size_t b = sizeof before - 1;
    size_t at = 0;
    while (at + b <= n && memcmp(line + at, before, b)) at++; /* no memmem on the console */
    if (at + b > n) return n;
    char *from = line + at + b, *to = from, *end = line + n;
    while (to < end && (*to == '-' || (*to >= '0' && *to <= '9'))) to++;
    if (to == from) return n;
    *from = '*';
    memmove(from + 1, to, (size_t)(end - to));
    return n - (size_t)(to - from) + 1;
}

/* The kit's own reader, plus add(). klog lines keep the "[title] " prefix, the file does not need it. */
static void *reader(void *unused) {
    (void)unused;
    char in[512], line[900], text[940];
    size_t n = 0;
    for (;;) {
        const ssize_t got = read(pipe_end, in, sizeof in);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) break;
        for (ssize_t i = 0; i < got; i++) {
            if (in[i] != '\n') line[n++] = in[i];
            if (in[i] != '\n' && n < sizeof line) continue;
            snprintf(text, sizeof text, "%s%.*s\n", prefix, (int)n, line);
            sceKernelDebugOutText(0, text);
            if (n) add(line, hide_user(line, n));
            n = 0;
        }
    }
    return NULL;
}

/* In place of sceKernelDebugOutText in the kit's console layer: lines that skip the pipe, among them the crash report. */
int pero_debug_out(int channel, const char *text) {
    const int r = sceKernelDebugOutText(channel, text);
    add(text, strcspn(text, "\n"));
    if (strstr(text, "unhandled signal") || strstr(text, "SIGNAL_")) {
        usleep(50000); /* let the reader take what is still in the pipe */
        flush();
    }
    return r;
}

/* Saves, menu settings and trophies go to /data/wild2recomp/user. The kit's own choice is the user folder beside eboot.bin, but
   the PS5 stores replace that whole folder on an update, and the saves would go with it. The kit keeps a folder that is
   already set (hos_main.c). If ours cannot be made, the kit's choice stays. */
static const char *choose_user_dir(void) {
    static const char dir[] = LOG_DIR "/user";
    struct stat info;
    mkdir(LOG_DIR, 0777);
    mkdir(dir, 0777);
    if (stat(dir, &info) || !S_ISDIR(info.st_mode)) return "beside the game (" LOG_DIR "/user could not be made)";
    hos_user_dir = dir;
    setenv("HOS_OPTIONS_FILE", LOG_DIR "/user/longshot_options.ini", 0);
    return dir;
}

/* In place of the kit's ps5_klog_capture_stderr, called first thing in main(). 0, or -1 with stderr left alone. */
int pero_log_capture(const char *title) {
    pthread_t thread;
    int ends[2];
    clock_gettime(CLOCK_MONOTONIC, &begin);
    snprintf(prefix, sizeof prefix, "%s", title ? title : "");

    const char *saves = choose_user_dir();
    rename(LOG_DIR "/log.txt", LOG_DIR "/log.prev.txt");
    unlink(LOG_DIR "/log.old.txt");
    file = open(LOG_DIR "/log.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);

    if (pipe(ends)) return -1;
    FILE *stream = fdopen(ends[1], "w");
    if (!stream) return close(ends[0]), close(ends[1]), -1;
    pipe_end = ends[0];
    if (pthread_create(&thread, NULL, reader, NULL)) return fclose(stream), close(ends[0]), -1;
    pthread_detach(thread);
    setvbuf(stream, NULL, _IOLBF, 0);
    fflush(stderr);
    stderr = stream; /* the console refuses dup2, so the stream moves and descriptor 2 does not */
    if (file >= 0 && !pthread_create(&thread, NULL, writer, NULL)) pthread_detach(thread);

    struct sw_version sw = {sizeof sw, "", 0};
    fprintf(stderr, "Wild2Recomp " VERSION " by MochiKernel, built on ps5-kit (Cloudiny) and Longshot (MagicBeanDev)\n");
    if (!sceKernelGetSystemSwVersion(&sw)) fprintf(stderr, "PS5 system software: %.*s\n", (int)sizeof sw.text, sw.text);
    fprintf(stderr, "saves: %s\n", saves);
    return 0;
}
