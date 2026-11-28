#ifndef HMC_KDE_DECORATION_H
#define HMC_KDE_DECORATION_H

struct wl_display;

struct wl_global *kde_decoration_manager_create(struct wl_display *display);

#endif
