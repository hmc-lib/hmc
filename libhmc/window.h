#ifndef HMC_WINDOW_H
#define HMC_WINDOW_H

#include "hmc.h"
#include "pointer.h"

#include <stdint.h>
#include <wayland-server.h>

struct window_pointer_interaction {
	bool active;
	uint32_t serial;
	struct pointer_handler handler, *original_handler;
};

enum window_mode {
	WINDOW_MODE_STACKED,
	WINDOW_MODE_TILED,
	WINDOW_MODE_FULLSCREEN,
};

struct window {
	struct hmc_window base;
	const struct window_impl *impl;
	const struct hmc_window_handler *handler;
	void *handler_data;

	struct compositor_view *view;
	struct view_handler view_handler;
	bool managed;
	unsigned mode;

	struct {
		struct window_pointer_interaction interaction;
		struct {
			int32_t x, y;
		} offset;

		bool pending;
		int32_t x, y;
	} move;

	struct {
		struct window_pointer_interaction interaction;
		struct {
			int32_t x, y;
		} offset;
		uint32_t edges;
	} resize;

	struct {
		bool pending, acknowledged;
		uint32_t width, height;
	} configure;
};

struct window_impl {
	void (*move)(struct window *window, int32_t x, int32_t y);
	void (*configure)(struct window *window, uint32_t width, uint32_t height);
	void (*focus)(struct window *window);
	void (*unfocus)(struct window *window);
	void (*close)(struct window *window);
	void (*set_mode)(struct window *window, enum window_mode mode);
};

extern struct wl_listener window_enter_listener;

bool window_initialize(struct window *window, const struct window_impl *impl, struct surface *surface);
void window_finalize(struct window *window);
void window_manage(struct window *window);
void window_unmanage(struct window *window);
void window_set_title(struct window *window, const char *title, size_t length);
void window_set_app_id(struct window *window, const char *app_id);
void window_set_parent(struct window *window, struct window *parent);
void window_begin_move(struct window *window, struct button *button);
void window_begin_resize(struct window *window, uint32_t edges, struct button *button);

#endif
