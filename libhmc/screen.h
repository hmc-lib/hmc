#ifndef HMC_SCREEN_H
#define HMC_SCREEN_H

#include "hmc.h"
#include "primary_plane.h"

#include <wayland-util.h>

struct output;
struct pixman_region32;

struct screen_modifier {
	void (*modify)(struct screen_modifier *modifier, const struct hmc_rectangle *geometry, struct pixman_region32 *usable);

	struct wl_list link;
};

struct screen {
	struct hmc_screen base;
	const struct hmc_screen_handler *handler;
	void *handler_data;

	struct wl_signal destroy_signal;
	uint8_t id;
	uint32_t crtc;

	struct {
		struct primary_plane primary;
		struct plane *cursor;
	} planes;

	struct wl_global *global;
	struct wl_list resources;

	struct wl_list outputs;
	struct wl_list modifiers;
	struct wl_list link;
};

bool screens_initialize(void);
void screens_finalize(void);

struct screen *screen_new(uint32_t crtc, struct output *output, struct plane *cursor_plane);
void screen_destroy(struct screen *screen);

static inline uint32_t
screen_mask(struct screen *screen)
{
	return 1 << screen->id;
}

void screen_update_usable_geometry(struct screen *screen);

#endif
