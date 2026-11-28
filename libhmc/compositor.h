#ifndef HMC_COMPOSITOR_H
#define HMC_COMPOSITOR_H

#include "view.h"

#include <stdbool.h>
#include <pixman.h>
#include <wayland-server.h>

struct hmc_compositor {
	struct pointer_handler *const pointer_handler;
	struct {
		struct wl_signal new_surface;
	} signal;
};

bool compositor_initialize(void);
void compositor_finalize(void);

struct compositor_view {
	struct view base;
	struct surface *surface;
	struct wld_buffer *buffer;
	struct window *window;
	struct compositor_view *parent;

	bool visible;

	uint32_t layer;

	pixman_box32_t extents;

	pixman_region32_t clip;

	struct {
		uint32_t width;
		uint32_t color;
		bool damaged;
	} border;

	struct wl_list link;
	struct wl_signal destroy_signal;
};

struct compositor_view *compositor_create_view(struct surface *surface);

void compositor_view_destroy(struct compositor_view *view);

struct compositor_view *compositor_view(struct view *view);

void compositor_view_set_parent(struct compositor_view *view, struct compositor_view *parent);

enum {
	COMPOSITOR_LAYER_BACKGROUND,
	COMPOSITOR_LAYER_BOTTOM,
	COMPOSITOR_LAYER_NORMAL,
	COMPOSITOR_LAYER_TOP,
	COMPOSITOR_LAYER_FULLSCREEN,
	COMPOSITOR_LAYER_OVERLAY,
};

void compositor_view_set_layer(struct compositor_view *view, uint32_t layer);
void compositor_sort_views(void);
void compositor_view_show(struct compositor_view *view);
void compositor_view_hide(struct compositor_view *view);

void compositor_view_set_border_color(struct compositor_view *view, uint32_t color);
void compositor_view_set_border_width(struct compositor_view *view, uint32_t width);
void compositor_damage_rect(int32_t x, int32_t y, uint32_t w, uint32_t h);

#endif
