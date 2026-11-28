#ifndef HMC_XDG_DECORATION_H
#define HMC_XDG_DECORATION_H

struct wl_display;

struct wl_global *xdg_decoration_manager_create(struct wl_display *display);

#endif
