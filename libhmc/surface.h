#ifndef HMC_SURFACE_H
#define HMC_SURFACE_H

#include "view.h"

#include <pixman.h>
#include <wayland-server.h>

enum {
	SURFACE_COMMIT_ATTACH = (1 << 0),
	SURFACE_COMMIT_DAMAGE = (1 << 1),
	SURFACE_COMMIT_OPAQUE = (1 << 2),
	SURFACE_COMMIT_INPUT = (1 << 3),
	SURFACE_COMMIT_FRAME = (1 << 4)
};

struct surface_state {
	struct wl_resource *buffer;
	struct wl_listener buffer_destroy_listener;

	pixman_region32_t damage;

	pixman_region32_t opaque;

	pixman_region32_t input;

	struct wl_list frame_callbacks;
};

struct surface {
	struct wl_resource *resource;

	struct surface_state state;

	struct {
		struct surface_state state;
		uint32_t commit;
		int32_t x, y;
	} pending;

	struct wld_buffer *buffer;
	struct view *view;
	struct view_handler view_handler;

	void (*role_commit)(struct surface *surface, void *data);
	void *role_data;
};

struct surface *surface_new(struct wl_client *client, uint32_t version, uint32_t id);
void surface_set_view(struct surface *surface, struct view *view);
void surface_set_role_commit(struct surface *surface, void (*commit)(struct surface *, void *), void *data);

#endif
