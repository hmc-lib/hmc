#ifndef HMC_XDG_SHELL_H
#define HMC_XDG_SHELL_H

struct wl_display;

struct wl_global *xdg_shell_create(struct wl_display *display);

#endif
