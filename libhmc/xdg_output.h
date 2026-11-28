#ifndef HMC_XDG_OUTPUT_H
#define HMC_XDG_OUTPUT_H

struct wl_display;
struct wl_global;

struct wl_global *
xdg_output_manager_create(struct wl_display *display);

#endif
