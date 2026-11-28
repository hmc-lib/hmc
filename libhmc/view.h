#ifndef HMC_VIEW_H
#define HMC_VIEW_H

#include "hmc.h"

#include <wayland-util.h>

struct view {
	const struct view_impl *impl;
	struct wl_list handlers;

	struct hmc_rectangle geometry;
	uint32_t screens;

	struct wld_buffer *buffer;
};

struct view_handler {
	const struct view_handler_impl *impl;
	struct wl_list link;
};

struct view_impl {
	bool (*update)(struct view *view);
	int (*attach)(struct view *view, struct wld_buffer *buffer);
	bool (*move)(struct view *view, int32_t x, int32_t y);
};

struct view_handler_impl {
	void (*frame)(struct view_handler *handler, uint32_t time);
	void (*attach)(struct view_handler *handler);
	void (*move)(struct view_handler *handler);
	void (*resize)(struct view_handler *handler, uint32_t old_width, uint32_t old_height);
	void (*screens)(struct view_handler *handler, uint32_t left, uint32_t entered);
};

int view_attach(struct view *view, struct wld_buffer *buffer);

bool view_update(struct view *view);

bool view_move(struct view *view, int32_t x, int32_t y);

void view_initialize(struct view *view, const struct view_impl *impl);

void view_finalize(struct view *view);

bool view_set_position(struct view *view, int32_t x, int32_t y);
bool view_set_size(struct view *view, uint32_t width, uint32_t height);
bool view_set_size_from_buffer(struct view *view, struct wld_buffer *bufer);
void view_set_screens(struct view *view, uint32_t screens);
void view_update_screens(struct view *view);

void view_frame(struct view *view, uint32_t time);

#endif
