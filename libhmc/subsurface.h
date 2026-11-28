#ifndef HMC_SUBSURFACE_H
#define HMC_SUBSURFACE_H

#include <stdint.h>

struct wl_client;

struct subsurface {
	struct wl_resource *resource;
};

struct subsurface *subsurface_new(struct wl_client *client, uint32_t version, uint32_t id);

#endif
