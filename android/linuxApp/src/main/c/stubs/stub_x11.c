/*
 * hakuX for Linux — a stand-in for libX11.so.6, for images without it (from Joey64's
 * stubs, GPL-3.0-or-later). Skia's library (libskiko-linux-arm64.so) names it
 * as needed and would not load at all otherwise.
 * Nothing here has an X server: every call answers "none".
 */
#include <stddef.h>

long XCloseDisplay(void) { return 0; }
long XCreateGC(void) { return 0; }
long XFree(void) { return 0; }
long XFreeGC(void) { return 0; }
long XGetGeometry(void) { return 0; }
long XGetWindowAttributes(void) { return 0; }
long XInitImage(void) { return 0; }
long XOpenDisplay(void) { return 0; }
long XPutImage(void) { return 0; }
long XQueryTree(void) { return 0; }
long XResourceManagerString(void) { return 0; }
long XrmGetResource(void) { return 0; }
long XrmGetStringDatabase(void) { return 0; }
