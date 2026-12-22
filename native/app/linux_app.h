/*
 * hakuX native core, app front end — the Linux program's own parts
 * (linux_main.c).
 */
#ifndef NATIVE_APP_LINUX_APP_H
#define NATIVE_APP_LINUX_APP_H

struct HleWindow;

/* The display's output, opened before the session starts. */
struct HleWindow *nc_linux_window(void);

#endif
