#ifndef HMC_PANEL_H
#define HMC_PANEL_H

#include <stdint.h>

struct surface;
struct wl_client;

struct panel *panel_new(struct wl_client *client, uint32_t version, uint32_t id, struct surface *surface);

#endif
