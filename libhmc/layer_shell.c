#include "layer_shell.h"
#include "compositor.h"
#include "internal.h"
#include "keyboard.h"
#include "output.h"
#include "screen.h"
#include "seat.h"
#include "surface.h"
#include "util.h"
#include "view.h"

#include <stdlib.h>
#include <wayland-server.h>
#include "wlr-layer-shell-unstable-v1-server-protocol.h"

#define ANCHOR_H (ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT)
#define ANCHOR_V (ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM)

struct layer_surface {
	struct wl_resource *resource;
	struct surface *surface;
	struct compositor_view *view;
	struct screen *screen;
	struct screen_modifier modifier;
	struct wl_listener surface_destroy_listener, screen_destroy_listener;
	struct view_handler view_handler;
	uint32_t layer, anchor, width, height, keyboard;
	int32_t zone, margin[4]; /* top right bottom left */
	bool configured, mapped, modifying;
	struct {
		uint32_t width, height;
	} sent;
};

static const uint32_t layer_rank[] = {
	[ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND] = COMPOSITOR_LAYER_BACKGROUND,
	[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM] = COMPOSITOR_LAYER_BOTTOM,
	[ZWLR_LAYER_SHELL_V1_LAYER_TOP] = COMPOSITOR_LAYER_TOP,
	[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY] = COMPOSITOR_LAYER_OVERLAY,
};

static int
zone_edge(struct layer_surface *ls)
{
	uint32_t a = ls->anchor;

	if (ls->zone <= 0)
		return -1;
	if ((a & ANCHOR_H) == ANCHOR_H || !(a & ANCHOR_H)) {
		if ((a & ANCHOR_V) == ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP)
			return ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP;
		if ((a & ANCHOR_V) == ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM)
			return ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM;
	}
	if ((a & ANCHOR_V) == ANCHOR_V || !(a & ANCHOR_V)) {
		if ((a & ANCHOR_H) == ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT)
			return ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT;
		if ((a & ANCHOR_H) == ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT)
			return ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
	}
	return -1;
}

static void
modify(struct screen_modifier *modifier, const struct hmc_rectangle *geom, pixman_region32_t *usable)
{
	struct layer_surface *ls = wl_container_of(modifier, ls, modifier);
	pixman_box32_t box = {geom->x, geom->y, geom->x + (int32_t)geom->width, geom->y + (int32_t)geom->height};

	switch (zone_edge(ls)) {
	case ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP:
		box.y1 = MAX(box.y1, geom->y + ls->margin[0] + ls->zone);
		break;
	case ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM:
		box.y2 = MIN(box.y2, geom->y + (int32_t)geom->height - ls->margin[2] - ls->zone);
		break;
	case ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT:
		box.x1 = MAX(box.x1, geom->x + ls->margin[3] + ls->zone);
		break;
	case ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT:
		box.x2 = MIN(box.x2, geom->x + (int32_t)geom->width - ls->margin[1] - ls->zone);
		break;
	}
	pixman_region32_reset(usable, &box);
}

static void
update_zone(struct layer_surface *ls)
{
	bool want = ls->mapped && zone_edge(ls) != -1;

	if (want != ls->modifying) {
		if (want)
			wl_list_insert(ls->screen->modifiers.prev, &ls->modifier.link);
		else
			wl_list_remove(&ls->modifier.link);
		ls->modifying = want;
	}
	screen_update_usable_geometry(ls->screen);
}

static void
place(struct layer_surface *ls)
{
	const struct hmc_rectangle *s = &ls->screen->base.geometry, *v = &ls->view->base.geometry;
	uint32_t a = ls->anchor;
	int32_t x, y;

	if ((a & ANCHOR_H) == ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT)
		x = s->x + ls->margin[3];
	else if ((a & ANCHOR_H) == ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT)
		x = s->x + (int32_t)s->width - (int32_t)v->width - ls->margin[1];
	else
		x = s->x + ((int32_t)s->width - (int32_t)v->width) / 2;

	if ((a & ANCHOR_V) == ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP)
		y = s->y + ls->margin[0];
	else if ((a & ANCHOR_V) == ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM)
		y = s->y + (int32_t)s->height - (int32_t)v->height - ls->margin[2];
	else
		y = s->y + ((int32_t)s->height - (int32_t)v->height) / 2;

	view_move(&ls->view->base, x, y);
}

static void
configure(struct layer_surface *ls)
{
	const struct hmc_rectangle *s = &ls->screen->base.geometry;
	uint32_t w = ls->width, h = ls->height;

	if (!w && (ls->anchor & ANCHOR_H) == ANCHOR_H)
		w = s->width - ls->margin[1] - ls->margin[3];
	if (!h && (ls->anchor & ANCHOR_V) == ANCHOR_V)
		h = s->height - ls->margin[0] - ls->margin[2];
	if (ls->configured && w == ls->sent.width && h == ls->sent.height)
		return;
	ls->sent.width = w, ls->sent.height = h, ls->configured = true;
	zwlr_layer_surface_v1_send_configure(ls->resource, wl_display_next_serial(hmc.display), w, h);
}

static void
commit(struct surface *surface, void *data)
{
	struct layer_surface *ls = data;

	configure(ls);
	if (surface->buffer && !ls->mapped) {
		ls->mapped = true;
		place(ls);
		compositor_view_show(ls->view);
		if (ls->keyboard == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)
			keyboard_set_focus(hmc.seat->keyboard, ls->view);
	} else if (!surface->buffer && ls->mapped) {
		ls->mapped = false, ls->configured = false;
		compositor_view_hide(ls->view);
	} else if (ls->mapped) {
		place(ls);
	}
	update_zone(ls);
}

static void
handle_resize(struct view_handler *handler, uint32_t old_width, uint32_t old_height)
{
	struct layer_surface *ls = wl_container_of(handler, ls, view_handler);
	if (ls->mapped)
		place(ls);
}

static const struct view_handler_impl view_handler_impl = {
	.resize = handle_resize,
};

static void
set_size(struct wl_client *c, struct wl_resource *r, uint32_t w, uint32_t h)
{
	struct layer_surface *ls = wl_resource_get_user_data(r);
	ls->width = w, ls->height = h;
}

static void
set_anchor(struct wl_client *c, struct wl_resource *r, uint32_t anchor)
{
	struct layer_surface *ls = wl_resource_get_user_data(r);
	ls->anchor = anchor;
}

static void
set_exclusive_zone(struct wl_client *c, struct wl_resource *r, int32_t zone)
{
	struct layer_surface *ls = wl_resource_get_user_data(r);
	ls->zone = zone;
}

static void
set_margin(struct wl_client *c, struct wl_resource *r, int32_t top, int32_t right, int32_t bottom, int32_t left)
{
	struct layer_surface *ls = wl_resource_get_user_data(r);
	ls->margin[0] = top, ls->margin[1] = right, ls->margin[2] = bottom, ls->margin[3] = left;
}

static void
set_keyboard_interactivity(struct wl_client *c, struct wl_resource *r, uint32_t k)
{
	struct layer_surface *ls = wl_resource_get_user_data(r);
	ls->keyboard = k;
}

static void
get_popup(struct wl_client *c, struct wl_resource *r, struct wl_resource *popup)
{
}

static void
ack_configure(struct wl_client *c, struct wl_resource *r, uint32_t serial)
{
}

static void
set_layer(struct wl_client *c, struct wl_resource *r, uint32_t layer)
{
	struct layer_surface *ls = wl_resource_get_user_data(r);

	if (layer > ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY)
		return;
	ls->layer = layer;
	compositor_view_set_layer(ls->view, layer_rank[layer]);
}

static void
destroy(struct wl_client *c, struct wl_resource *r)
{
	wl_resource_destroy(r);
}

static const struct zwlr_layer_surface_v1_interface layer_surface_impl = {
	.set_size = set_size,
	.set_anchor = set_anchor,
	.set_exclusive_zone = set_exclusive_zone,
	.set_margin = set_margin,
	.set_keyboard_interactivity = set_keyboard_interactivity,
	.get_popup = get_popup,
	.ack_configure = ack_configure,
	.destroy = destroy,
	.set_layer = set_layer,
};

static void
destroy_layer_surface(struct wl_resource *resource)
{
	struct layer_surface *ls = wl_resource_get_user_data(resource);

	if (ls->modifying) {
		wl_list_remove(&ls->modifier.link);
		screen_update_usable_geometry(ls->screen);
	}
	wl_list_remove(&ls->screen_destroy_listener.link);
	if (ls->surface) {
		wl_list_remove(&ls->surface_destroy_listener.link);
		surface_set_role_commit(ls->surface, NULL, NULL);
	}
	compositor_view_destroy(ls->view);
	free(ls);
}

static void
handle_surface_destroy(struct wl_listener *listener, void *data)
{
	struct layer_surface *ls = wl_container_of(listener, ls, surface_destroy_listener);

	wl_list_remove(&ls->surface_destroy_listener.link);
	ls->surface = NULL;
	wl_resource_destroy(ls->resource);
}

static void
handle_screen_destroy(struct wl_listener *listener, void *data)
{
	struct layer_surface *ls = wl_container_of(listener, ls, screen_destroy_listener);

	if (ls->modifying)
		wl_list_remove(&ls->modifier.link);
	ls->modifying = false;
	zwlr_layer_surface_v1_send_closed(ls->resource);
}

static void
get_layer_surface(struct wl_client *client, struct wl_resource *resource, uint32_t id,
                  struct wl_resource *surface_resource, struct wl_resource *output_resource,
                  uint32_t layer, const char *namespace)
{
	struct surface *surface = wl_resource_get_user_data(surface_resource);
	struct layer_surface *ls;

	if (layer > ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY) {
		wl_resource_post_error(resource, ZWLR_LAYER_SHELL_V1_ERROR_INVALID_LAYER, "invalid layer");
		return;
	}
	if (!(ls = calloc(1, sizeof(*ls))))
		goto nomem;
	ls->resource = wl_resource_create(client, &zwlr_layer_surface_v1_interface, wl_resource_get_version(resource), id);
	if (!ls->resource)
		goto nomem_free;
	if (!(ls->view = compositor_create_view(surface))) {
		wl_resource_destroy(ls->resource);
		goto nomem_free;
	}
	if (output_resource) {
		struct output *output = wl_resource_get_user_data(output_resource);
		ls->screen = output->screen;
	} else {
		ls->screen = wl_container_of(hmc.screens.next, ls->screen, link);
	}
	ls->surface = surface;
	ls->layer = layer;
	ls->modifier.modify = modify;
	ls->view_handler.impl = &view_handler_impl;
	wl_list_insert(&ls->view->base.handlers, &ls->view_handler.link);
	compositor_view_set_layer(ls->view, layer_rank[layer]);
	ls->surface_destroy_listener.notify = handle_surface_destroy;
	wl_resource_add_destroy_listener(surface->resource, &ls->surface_destroy_listener);
	ls->screen_destroy_listener.notify = handle_screen_destroy;
	wl_signal_add(&ls->screen->destroy_signal, &ls->screen_destroy_listener);
	surface_set_role_commit(surface, commit, ls);
	wl_resource_set_implementation(ls->resource, &layer_surface_impl, ls, destroy_layer_surface);
	return;

nomem_free:
	free(ls);
nomem:
	wl_client_post_no_memory(client);
}

static void
shell_destroy(struct wl_client *c, struct wl_resource *r)
{
	wl_resource_destroy(r);
}

static const struct zwlr_layer_shell_v1_interface layer_shell_impl = {
	.get_layer_surface = get_layer_surface,
	.destroy = shell_destroy,
};

static void
bind_layer_shell(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *resource;

	if (!(resource = wl_resource_create(client, &zwlr_layer_shell_v1_interface, version, id))) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(resource, &layer_shell_impl, NULL, NULL);
}

struct wl_global *
layer_shell_create(struct wl_display *display)
{
	return wl_global_create(display, &zwlr_layer_shell_v1_interface, 4, NULL, &bind_layer_shell);
}
