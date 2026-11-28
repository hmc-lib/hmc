#ifndef HMC_PLANE_H
#define HMC_PLANE_H

#include "plane.h"
#include "view.h"

#include <wayland-server.h>

struct plane {
	struct view view;
	struct screen *screen;
	uint32_t id, fb;
	int type;
	uint32_t possible_crtcs;
	struct wl_listener hmc_listener;
	struct wl_list link;
};

struct plane *plane_new(uint32_t id);
void plane_destroy(struct plane *plane);

#endif
