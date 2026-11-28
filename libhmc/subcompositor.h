#ifndef HMC_SUBCOMPOSITOR_H
#define HMC_SUBCOMPOSITOR_H

struct wl_display;

struct wl_global *subcompositor_create(struct wl_display *display);

#endif
