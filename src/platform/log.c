#include "platform/log.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    char reserved[45];
    char message[3075];
} po_notification;

int sceKernelDebugOutText(int channel, const char *text);
int sceKernelSendNotificationRequest(int device, po_notification *request, size_t size, int blocking);

void po_log(const char *fmt, ...) {
    char line[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    char out[560];
    snprintf(out, sizeof out, "[Wild2Recomp] %s\n", line);
    sceKernelDebugOutText(0, out);
    fputs(out, stdout);
    fflush(stdout);
}

void po_notify(const char *text) {
    po_notification request = {0};
    snprintf(request.message, sizeof request.message, "%s", text);
    sceKernelSendNotificationRequest(0, &request, sizeof request, 0);
}
