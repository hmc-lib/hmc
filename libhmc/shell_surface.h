#ifndef HMC_SHELL_SURFACE_H
#define HMC_SHELL_SURFACE_H

#include <stdint.h>

struct surface;
struct wl_client;

struct shell_surface *shell_surface_new(struct wl_client *client, uint32_t version, uint32_t id, struct surface *surface);

#endif
