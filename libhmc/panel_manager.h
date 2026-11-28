#ifndef HMC_PANEL_MANAGER_H
#define HMC_PANEL_MANAGER_H

struct wl_display;

struct wl_global *panel_manager_create(struct wl_display *display);

#endif
