#ifndef HMC_PRIMARY_PLANE_H
#define HMC_PRIMARY_PLANE_H

#include "drm.h"
#include "mode.h"
#include "view.h"

#include <stdint.h>
#include <stdbool.h>
#include <wayland-server.h>

struct primary_plane {
	uint32_t crtc;
	drmModeCrtcPtr original_crtc_state;
	struct mode mode;
	struct view view;
	struct wl_array connectors;
	bool need_modeset;
	struct drm_handler drm_handler;
	struct wl_listener hmc_listener;
};

bool primary_plane_initialize(struct primary_plane *plane, uint32_t crtc, struct mode *mode, uint32_t *connectors, uint32_t num_connectors);
void primary_plane_finalize(struct primary_plane *plane);

#endif
