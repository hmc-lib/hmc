#include "window.h"
#include "compositor.h"
#include "event.h"
#include "internal.h"
#include "keyboard.h"
#include "seat.h"
#include "hmc.h"
#include "util.h"
#include "view.h"

#include <stdlib.h>
#include <string.h>

#define INTERNAL(w) ((struct window *)(w))

static const struct hmc_window_handler null_handler;

static void
handle_window_enter(struct wl_listener *listener, void *data)
{
	struct event *event = data;
	struct input_focus_event_data *event_data = event->data;
	struct window *window;

	if (event->type != INPUT_FOCUS_EVENT_CHANGED)
		return;

	if (!event_data->new || !(window = event_data->new->window))
		return;

	if (window->handler->entered)
		window->handler->entered(window->handler_data);
}

struct wl_listener window_enter_listener = {
	.notify = handle_window_enter,
};

static void
begin_interaction(struct window_pointer_interaction *interaction, struct button *button)
{
	if (button) {
		interaction->serial = button->press.serial;
		interaction->original_handler = button->handler;
		button->handler = &interaction->handler;
	} else {
		interaction->original_handler = NULL;
	}

	interaction->active = true;
	wl_list_insert(&hmc.seat->pointer->handlers, &interaction->handler.link);
}

static void
end_interaction(struct window_pointer_interaction *interaction, struct button *button)
{
	if (!interaction->active)
		return;

	if (interaction->original_handler) {
		if (!button) {
			button = pointer_get_button(hmc.seat->pointer, interaction->serial);

			if (!button) {
				WARNING("No button with serial %u\n", interaction->serial);
				goto remove;
			}
		}

		interaction->original_handler->button(interaction->original_handler, get_time(), button, WL_POINTER_BUTTON_STATE_RELEASED);
	}

remove:
	interaction->active = false;
	wl_list_remove(&interaction->handler.link);
}

static void
flush(struct window *window)
{
	if (window->move.pending) {
		if (window->impl->move)
			window->impl->move(window, window->move.x, window->move.y);

		view_move(&window->view->base, window->move.x, window->move.y);
		window->move.pending = false;
	}
}

EXPORT void
hmc_window_set_handler(struct hmc_window *base, const struct hmc_window_handler *handler, void *data)
{
	struct window *window = INTERNAL(base);

	window->handler = handler;
	window->handler_data = data;
}

EXPORT void
hmc_window_close(struct hmc_window *base)
{
	struct window *window = INTERNAL(base);

	if (window->impl->close)
		window->impl->close(window);
}

EXPORT void
hmc_window_show(struct hmc_window *window)
{
	compositor_view_show(INTERNAL(window)->view);
}

EXPORT void
hmc_window_hide(struct hmc_window *window)
{
	compositor_view_hide(INTERNAL(window)->view);
}

EXPORT void
hmc_window_focus(struct hmc_window *base)
{
	struct window *window = INTERNAL(base);
	struct compositor_view *new = window ? window->view : NULL, *old = hmc.seat->keyboard->focus.view;

	if (new == old)
		return;

	if (window && window->impl->focus)
		window->impl->focus(window);
	if (old && old->window && old->window->impl->unfocus)
		old->window->impl->unfocus(old->window);

	keyboard_set_focus(hmc.seat->keyboard, new);
}

EXPORT void
hmc_window_set_stacked(struct hmc_window *base)
{
	struct window *window = INTERNAL(base);

	flush(window);
	window->configure.pending = false;
	window->configure.width = 0;
	window->configure.height = 0;
	if (window->impl->set_mode)
		window->impl->set_mode(window, WINDOW_MODE_STACKED);
	window->mode = WINDOW_MODE_STACKED;
	compositor_view_set_layer(window->view, COMPOSITOR_LAYER_NORMAL);
}

EXPORT void
hmc_window_set_tiled(struct hmc_window *base)
{
	struct window *window = INTERNAL(base);

	end_interaction(&window->move.interaction, NULL);
	end_interaction(&window->resize.interaction, NULL);
	if (window->impl->set_mode)
		window->impl->set_mode(window, WINDOW_MODE_TILED);
	window->mode = WINDOW_MODE_TILED;
	compositor_view_set_layer(window->view, COMPOSITOR_LAYER_NORMAL);
}

EXPORT void
hmc_window_set_fullscreen(struct hmc_window *base, struct hmc_screen *screen)
{
	struct window *window = INTERNAL(base);

	if (window->impl->set_mode)
		window->impl->set_mode(window, WINDOW_MODE_FULLSCREEN);
	window->mode = WINDOW_MODE_FULLSCREEN;
	/* Above bars, below overlays. */
	compositor_view_set_layer(window->view, COMPOSITOR_LAYER_FULLSCREEN);
}

EXPORT void
hmc_window_set_position(struct hmc_window *base, int32_t x, int32_t y)
{
	struct window *window = INTERNAL(base);
	struct hmc_rectangle *geometry = &window->view->base.geometry;

	if (x == geometry->x && y == geometry->y) {
		window->move.pending = false;
		return;
	}

	window->move.x = x;
	window->move.y = y;
	window->move.pending = true;

	if (!window->configure.pending)
		flush(window);
}

EXPORT void
hmc_window_set_size(struct hmc_window *base, uint32_t width, uint32_t height)
{
	struct window *window = INTERNAL(base);
	struct hmc_rectangle *geom = &window->view->base.geometry;

	if ((window->configure.pending && width == window->configure.width && height == window->configure.height)
	 || (!window->configure.pending && width == geom->width && height == geom->height))
	{
		return;
	}

	window->impl->configure(window, width, height);

	if (window->mode == WINDOW_MODE_TILED) {
		window->configure.width = width;
		window->configure.height = height;
		window->configure.pending = true;
	}
}

EXPORT void
hmc_window_set_geometry(struct hmc_window *window, const struct hmc_rectangle *geometry)
{
	hmc_window_set_size(window, geometry->width, geometry->height);
	hmc_window_set_position(window, geometry->x, geometry->y);
}

EXPORT void
hmc_window_set_border(struct hmc_window *window, uint32_t border_color, uint32_t border_width)
{
	struct compositor_view *view = INTERNAL(window)->view;

	compositor_view_set_border_color(view, border_color);
	compositor_view_set_border_width(view, border_width);
}

EXPORT void
hmc_window_begin_move(struct hmc_window *window)
{
	window_begin_move(INTERNAL(window), NULL);
}

EXPORT void
hmc_window_end_move(struct hmc_window *window)
{
	end_interaction(&INTERNAL(window)->move.interaction, NULL);
}

EXPORT void
hmc_window_begin_resize(struct hmc_window *window, uint32_t edges)
{
	window_begin_resize(INTERNAL(window), edges, NULL);
}

EXPORT void
hmc_window_end_resize(struct hmc_window *window)
{
	end_interaction(&INTERNAL(window)->resize.interaction, NULL);
}

static bool
move_motion(struct pointer_handler *handler, uint32_t time, wl_fixed_t fx, wl_fixed_t fy)
{
	struct window *window = wl_container_of(handler, window, move.interaction.handler);
	int32_t x = wl_fixed_to_int(fx) + window->move.offset.x,
	        y = wl_fixed_to_int(fy) + window->move.offset.y;

	view_move(&window->view->base, x, y);
	return true;
}

static bool
resize_motion(struct pointer_handler *handler, uint32_t time, wl_fixed_t fx, wl_fixed_t fy)
{
	struct window *window = wl_container_of(handler, window, resize.interaction.handler);
	const struct hmc_rectangle *geometry = &window->view->base.geometry;
	uint32_t width = geometry->width, height = geometry->height;

	if (window->resize.edges & HMC_WINDOW_EDGE_LEFT)
		width -= wl_fixed_to_int(fx) + window->resize.offset.x - geometry->x;
	else if (window->resize.edges & HMC_WINDOW_EDGE_RIGHT)
		width = wl_fixed_to_int(fx) + window->resize.offset.x - geometry->x;

	if (window->resize.edges & HMC_WINDOW_EDGE_TOP)
		height -= wl_fixed_to_int(fy) + window->resize.offset.y - geometry->y;
	else if (window->resize.edges & HMC_WINDOW_EDGE_BOTTOM)
		height = wl_fixed_to_int(fy) + window->resize.offset.y - geometry->y;

	window->impl->configure(window, width, height);

	return true;
}

static bool
handle_button(struct pointer_handler *handler, uint32_t time, struct button *button, uint32_t state)
{
	struct window_pointer_interaction *interaction = wl_container_of(handler, interaction, handler);

	if (state != WL_POINTER_BUTTON_STATE_RELEASED || !interaction->original_handler)
		return false;

	end_interaction(interaction, button);
	return true;
}

static void
handle_attach(struct view_handler *handler)
{
	struct window *window = wl_container_of(handler, window, view_handler);

	if (window->configure.acknowledged)
		flush(window);
	window->configure.pending = false;
}

static void
handle_resize(struct view_handler *handler, uint32_t old_width, uint32_t old_height)
{
	struct window *window = wl_container_of(handler, window, view_handler);

	if (window->resize.interaction.active && window->resize.edges & (HMC_WINDOW_EDGE_TOP | HMC_WINDOW_EDGE_LEFT)) {
		const struct hmc_rectangle *geometry = &window->view->base.geometry;
		int32_t x = geometry->x, y = geometry->y;

		if (window->resize.edges & HMC_WINDOW_EDGE_LEFT)
			x += old_width - geometry->width;
		if (window->resize.edges & HMC_WINDOW_EDGE_TOP)
			y += old_height - geometry->height;

		view_move(&window->view->base, x, y);
	}
}

static const struct view_handler_impl view_handler_impl = {
	.attach = handle_attach,
	.resize = handle_resize,
};

bool
window_initialize(struct window *window, const struct window_impl *impl, struct surface *surface)
{
	DEBUG("Initializing window, %p\n", window);

	window->base.title = NULL;
	window->base.app_id = NULL;
	window->base.parent = NULL;

	if (!(window->view = compositor_create_view(surface)))
		return false;

	window->impl = impl;
	window->handler = &null_handler;
	window->view_handler.impl = &view_handler_impl;
	window->view->window = window;
	window->managed = false;
	window->mode = WINDOW_MODE_STACKED;
	window->move.pending = false;
	window->move.interaction.active = false;
	window->move.interaction.handler = (struct pointer_handler){
		.motion = move_motion,
		.button = handle_button,
	};
	window->configure.pending = false;
	window->configure.width = 0;
	window->configure.height = 0;
	window->resize.interaction.active = false;
	window->resize.interaction.handler = (struct pointer_handler){
		.motion = resize_motion,
		.button = handle_button,
	};

	wl_list_insert(&window->view->base.handlers, &window->view_handler.link);

	return true;
}

void
window_finalize(struct window *window)
{
	DEBUG("Finalizing window, %p\n", window);

	window_unmanage(window);
	compositor_view_destroy(window->view);
	free(window->base.title);
	free(window->base.app_id);
}

void
window_manage(struct window *window)
{
	if (window->managed)
		return;

	hmc.manager->new_window(&window->base);
	window->managed = true;
}

void
window_unmanage(struct window *window)
{
	if (!window->managed)
		return;

	if (window->handler->destroy)
		window->handler->destroy(window->handler_data);
	window->handler = &null_handler;
	window->managed = false;
}

void
window_set_title(struct window *window, const char *title, size_t length)
{
	free(window->base.title);
	window->base.title = strndup(title, length);

	if (window->handler->title_changed)
		window->handler->title_changed(window->handler_data);
}

void
window_set_app_id(struct window *window, const char *app_id)
{
	free(window->base.app_id);
	window->base.app_id = strdup(app_id);

	if (window->handler->app_id_changed)
		window->handler->app_id_changed(window->handler_data);
}

void
window_set_parent(struct window *window, struct window *parent)
{
	if (window->base.parent == &parent->base)
		return;

	compositor_view_set_parent(window->view, parent->view);
	window->base.parent = &parent->base;

	if (window->handler->parent_changed)
		window->handler->parent_changed(window->handler_data);
}

void
window_begin_move(struct window *window, struct button *button)
{
	if (window->mode != WINDOW_MODE_STACKED && window->handler->move)
		window->handler->move(window->handler_data);

	if (window->mode != WINDOW_MODE_STACKED || window->move.interaction.active)
		return;

	struct hmc_rectangle *geometry = &window->view->base.geometry;
	int32_t px = wl_fixed_to_int(hmc.seat->pointer->x),
	        py = wl_fixed_to_int(hmc.seat->pointer->y);

	begin_interaction(&window->move.interaction, button);
	window->move.offset.x = geometry->x - px;
	window->move.offset.y = geometry->y - py;
}

void
window_begin_resize(struct window *window, uint32_t edges, struct button *button)
{
	if (window->mode != WINDOW_MODE_STACKED && window->handler->resize)
		window->handler->resize(window->handler_data);

	if (window->mode != WINDOW_MODE_STACKED || window->resize.interaction.active)
		return;

	struct hmc_rectangle *geometry = &window->view->base.geometry;
	int32_t px = wl_fixed_to_int(hmc.seat->pointer->x),
	        py = wl_fixed_to_int(hmc.seat->pointer->y);

	begin_interaction(&window->resize.interaction, button);

	if (!edges) {
		edges |= (px < geometry->x + geometry->width / 2) ? HMC_WINDOW_EDGE_LEFT : HMC_WINDOW_EDGE_RIGHT;
		edges |= (py < geometry->y + geometry->height / 2) ? HMC_WINDOW_EDGE_TOP : HMC_WINDOW_EDGE_BOTTOM;
	}

	window->resize.offset.x = geometry->x - px + ((edges & HMC_WINDOW_EDGE_RIGHT) ? geometry->width : 0);
	window->resize.offset.y = geometry->y - py + ((edges & HMC_WINDOW_EDGE_BOTTOM) ? geometry->height : 0);
	window->resize.edges = edges;
}
