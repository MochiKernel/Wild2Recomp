#pragma once

/* Log to the console's klog and stdout. */
void po_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Small popup on the PS5 screen. */
void po_notify(const char *text);
