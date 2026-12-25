/* Diagnosis (HOS_PERO_DIAG=1): list every game thread four times, 5 seconds apart.
   Lifted code writes straight to the registers in Ctx, so a busy thread shows a different lr in each list and a stuck one
   stays the same. */
#include "hos.h"
#include <pthread.h>
#include "posix/windows.h"   /* VirtualQuery: the kit's Windows layer */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void hos_thread_dump(void);   /* hos_thread.c */

/* A guest address that is safe to read. */
static int readable(uint64_t address) {
    MEMORY_BASIC_INFORMATION mbi;
    return address > 0x100000 && address < HOS_GUEST_SPACE - 0x200 &&
           VirtualQuery(GP(address), &mbi, sizeof mbi) && mbi.State == MEM_COMMIT;
}

/* Print the text reached by the words in an object (heap name, resource file name). */
static void dump_object(FILE *out, const char *what, uint64_t object, int size) {
    if (!readable(object)) return;
    for (int at = 0; at < size; at += 8) {
        const uint64_t value = G64(object + at);
        char text[64] = "";
        uint64_t source = value;
        for (int hop = 0; hop < 2 && !text[0] && readable(source); hop++, source = G64(source)) {
            const unsigned char *p = (const unsigned char *)GP(source);
            int n = 0;
            while (n < 63 && p[n] >= 0x20 && p[n] < 0x7f) n++;
            if (n >= 4 && (!p[n] || n == 63)) { memcpy(text, p, (size_t)n); text[n] = 0; }
        }
        fprintf(out, "%s +%#x = %#llx %s\n", what, at, (unsigned long long)value, text);
    }
}

/* Inserted by scripts/splice.py after the alloc in f_8142a9e4: x0 = result, x19 = resource object.
   Written straight to a file: the console log is lost if the app dies right after this. */
void pero_heap_check(Ctx *c) {
    static int reported;
    if (c->x[0] || reported++) return;
    FILE *out = fopen("/data/perounce/heap.log", "w");
    if (!out) return;
    const uint64_t owner = c->x[19], heap = readable(owner) ? G64(owner + 0x48) : 0;
    fprintf(out, "alloc 0x78 failed: heap %#llx, object %#llx\n", (unsigned long long)heap, (unsigned long long)owner);
    fflush(out);
    dump_object(out, "heap", heap, 0x100);
    fflush(out);
    dump_object(out, "object", owner, 0x80);
    if (readable(owner) && readable(G64(owner + 0x50))) dump_object(out, "resource", G64(G64(owner + 0x50) + 0x38), 0x40);
    fclose(out);
    /* The whole heap (to analyse on a computer): start address, size, object, then its bytes. */
    if (!readable(heap) || !readable(owner)) return;
    const uint64_t head[4] = {G64(heap + 0x38), G64(heap + 0x40), heap, owner};
    if (head[1] > 64u << 20 || !readable(head[0])) return;
    FILE *raw = fopen("/data/perounce/heap.bin", "wb");
    if (!raw) return;
    fwrite(head, 1, sizeof head, raw);
    fwrite(GP(owner), 1, 0x200, raw);
    fwrite(GP(head[0]), 1, (size_t)head[1], raw);
    fclose(raw);
}

/* Copy guest memory on request, to compare it with the original files on a computer. Requests are written over FTP to
   copy.req (one "address length" in hex per line); the results are copy_<address>.bin in the same folder. */
static void copy_requested(void) {
    FILE *request = fopen("/data/perounce/copy.req", "r");
    if (!request) return;
    unsigned long long address, length;
    while (fscanf(request, "%llx %llx", &address, &length) == 2) {
        char path[80];
        snprintf(path, sizeof path, "/data/perounce/copy_%llx.bin", address);
        FILE *out = fopen(path, "wb");
        if (!out) continue;
        uint64_t done = 0;
        while (done < length && length <= (64u << 20)) {
            const uint64_t step = length - done < 4096 ? length - done : 4096;
            if (!readable(address + done)) break;
            fwrite(GP(address + done), 1, step, out);
            done += step;
        }
        fclose(out);
        hos_log("[pero] copy %#llx: %llu of %llu bytes", address, (unsigned long long)done, length);
    }
    fclose(request);
    remove("/data/perounce/copy.req");
}

static void *diag_main(void *unused) {
    (void)unused;
    sleep(25);
    for (int i = 1; i <= 4; i++) {
        hos_log("[pero] thread list %d/4", i);
        hos_thread_dump();
        sleep(5);
    }
    hos_log("[pero] thread list done");
    for (;;) { copy_requested(); sleep(2); }
    return NULL;
}

void pero_diag_start(void) {
    static int started;
    const char *on = getenv("HOS_PERO_DIAG");
    pthread_t thread;
    if (started || !on || *on != '1') return;
    started = 1;
    if (!pthread_create(&thread, NULL, diag_main, NULL)) pthread_detach(thread);
}
