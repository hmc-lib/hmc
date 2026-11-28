#include "hmc.h"
#include "compositor.h"
#include "data_device_manager.h"
#include "drm.h"
#include "event.h"
#include "internal.h"
#include "launch.h"
#include "output.h"
#include "pointer.h"
#include "region.h"
#include "screen.h"
#include "seat.h"
#include "shm.h"
#include "surface.h"
#include "util.h"
#include "view.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <assert.h>
#include <wld/wld.h>
#include <wld/drm.h>
#include <xkbcommon/xkbcommon-keysyms.h>

struct target {
	struct wld_surface *surface;
	struct wld_buffer *next_buffer, *current_buffer;
	struct view *view;
	struct view_handler view_handler;
	uint32_t mask;
	struct wld_buffer *bg; /* scaled wallpaper */
	unsigned bg_gen;

	struct wl_listener screen_destroy_listener;
};

static bool handle_motion(struct pointer_handler *handler, uint32_t time, wl_fixed_t x, wl_fixed_t y);
static void perform_update(void *data);
static void schedule_updates(uint32_t screens);

static struct pointer_handler pointer_handler = {
	.motion = handle_motion,
};

static struct {
	struct wl_list views;
	pixman_region32_t damage, opaque;
	struct wl_listener hmc_listener;

	uint32_t pending_flips;

	uint32_t scheduled_updates;

	bool updating;
	struct wl_global *global;
} compositor;

struct hmc_compositor hmc_compositor = {
	.pointer_handler = &pointer_handler,
};

static void
handle_screen_destroy(struct wl_listener *listener, void *data)
{
	struct target *target = wl_container_of(listener, target, screen_destroy_listener);

	wld_destroy_surface(target->surface);
	if (target->bg)
		wld_buffer_unreference(target->bg);
	free(target);
}

static struct target *
target_get(struct screen *screen)
{
	struct wl_listener *listener = wl_signal_get(&screen->destroy_signal, &handle_screen_destroy);
	struct target *target;

	return listener ? wl_container_of(listener, target, screen_destroy_listener) : NULL;
}

static void
handle_screen_frame(struct view_handler *handler, uint32_t time)
{
	struct target *target = wl_container_of(handler, target, view_handler);
	struct compositor_view *view;

	compositor.pending_flips &= ~target->mask;

	wl_list_for_each (view, &compositor.views, link) {
		if (view->visible && view->base.screens & target->mask)
			view_frame(&view->base, time);
	}

	if (target->current_buffer)
		wld_surface_release(target->surface, target->current_buffer);

	target->current_buffer = target->next_buffer;

	if (compositor.scheduled_updates && !compositor.updating)
		perform_update(NULL);
}

static const struct view_handler_impl screen_view_handler = {
	.frame = handle_screen_frame,
};

/* software cursor */
static void
soft_cursor(struct target *target, struct wld_buffer *b, pixman_region32_t *damage)
{
	struct pointer *p = hmc.seat->pointer;
	struct wld_buffer *c = p->cursor.buffer;
	const struct hmc_rectangle *g = &p->cursor.view.geometry, *t = &target->view->geometry;
	pixman_image_t *d, *s;

	if (!b || !c || !p->cursor.view.buffer || !wld_map(b) || !wld_map(c))
		return;
	d = pixman_image_create_bits_no_clear(PIXMAN_x8r8g8b8, b->width, b->height, b->map, b->pitch);
	s = pixman_image_create_bits_no_clear(PIXMAN_a8r8g8b8, c->width, c->height, c->map, c->pitch);
	if (d && s) {
		pixman_image_set_clip_region32(d, damage);
		pixman_image_composite32(PIXMAN_OP_OVER, s, NULL, d, 0, 0, 0, 0, g->x - t->x, g->y - t->y, c->width, c->height);
	}
	if (d)
		pixman_image_unref(d);
	if (s)
		pixman_image_unref(s);
}

static int
target_swap_buffers(struct target *target, struct screen *screen, pixman_region32_t *damage)
{
	target->next_buffer = wld_surface_take(target->surface);
	if (!screen->planes.cursor)
		soft_cursor(target, target->next_buffer, damage);
	return view_attach(target->view, target->next_buffer);
}

/* damage cursor area */
void
compositor_damage_rect(int32_t x, int32_t y, uint32_t w, uint32_t h)
{
	pixman_region32_union_rect(&compositor.damage, &compositor.damage, x, y, w, h);
	if (hmc.active)
		schedule_updates(-1);
}

static struct target *
target_new(struct screen *screen)
{
	struct target *target;
	struct hmc_rectangle *geom = &screen->base.geometry;

	if (!(target = malloc(sizeof(*target))))
		goto error0;

	target->surface = wld_create_surface(hmc.drm->context, geom->width, geom->height, WLD_FORMAT_XRGB8888, WLD_DRM_FLAG_SCANOUT);

	if (!target->surface)
		goto error1;

	target->view = &screen->planes.primary.view;
	target->view_handler.impl = &screen_view_handler;
	wl_list_insert(&target->view->handlers, &target->view_handler.link);
	target->current_buffer = target->next_buffer = NULL;
	target->bg = NULL, target->bg_gen = 0;
	target->mask = screen_mask(screen);

	target->screen_destroy_listener.notify = &handle_screen_destroy;
	wl_signal_add(&screen->destroy_signal, &target->screen_destroy_listener);

	return target;

error1:
	free(target);
error0:
	return NULL;
}

static pixman_image_t *wall;
static unsigned wall_gen = 1;
static int sig_pipe[2] = {-1, -1};

static void schedule_updates(uint32_t screens);

static void
free_bits(pixman_image_t *img, void *data)
{
	free(data);
}

/* read P6 ppm */
static pixman_image_t *
ppm_load(const char *path)
{
	FILE *f = fopen(path, "rb");
	pixman_image_t *img = NULL;
	unsigned w, h, max;
	uint32_t *px;
	unsigned char *b;
	size_t n;

	if (!f)
		return NULL;
	if (fscanf(f, "P6 %u %u %u", &w, &h, &max) == 3 && fgetc(f) != EOF && max == 255 &&
	    w && h && w <= 8192 && h <= 8192 && (px = malloc((size_t)w * h * 4))) {
		n = (size_t)w * h;
		b = (unsigned char *)px + n; /* expand in place */
		if (fread(b, 3, n, f) == n) {
			for (size_t i = 0; i < n; ++i, b += 3)
				px[i] = 0xff000000 | b[0] << 16 | b[1] << 8 | b[2];
			img = pixman_image_create_bits(PIXMAN_x8r8g8b8, w, h, px, w * 4);
		}
		if (img)
			pixman_image_set_destroy_function(img, free_bits, px);
		else
			free(px);
	}
	fclose(f);
	return img;
}

static void
wall_load(void)
{
	char path[512];
	const char *p = getenv("WALL"), *run = getenv("XDG_RUNTIME_DIR");
	struct screen *screen;

	if (!p && run && snprintf(path, sizeof(path), "%s/wall.ppm", run) < (int)sizeof(path))
		p = path;
	if (wall)
		pixman_image_unref(wall);
	wall = p ? ppm_load(p) : NULL;
	++wall_gen;
	wl_list_for_each (screen, &hmc.screens, link) {
		struct hmc_rectangle *g = &screen->base.geometry;
		pixman_region32_union_rect(&compositor.damage, &compositor.damage, g->x, g->y, g->width, g->height);
	}
	schedule_updates(-1);
}

/* cover, or tile */
static struct wld_buffer *
target_bg(struct target *target)
{
	uint32_t w = target->view->geometry.width, h = target->view->geometry.height;
	struct wld_buffer *b;
	pixman_image_t *dst;
	pixman_transform_t t;
	double iw, ih, s;

	if (target->bg_gen == wall_gen)
		return target->bg;
	target->bg_gen = wall_gen;
	if (target->bg)
		wld_buffer_unreference(target->bg);
	target->bg = NULL;
	if (!wall || !(b = wld_create_buffer(hmc.drm->context, w, h, WLD_FORMAT_XRGB8888, WLD_FLAG_MAP)))
		return NULL;
	if (!wld_map(b)) {
		wld_buffer_unreference(b);
		return NULL;
	}
	iw = pixman_image_get_width(wall), ih = pixman_image_get_height(wall);
	s = w / iw > h / ih ? w / iw : h / ih;
	pixman_transform_init_identity(&t);
	if (iw > 64 || ih > 64) { /* else tile */
		t.matrix[0][0] = t.matrix[1][1] = pixman_double_to_fixed(1 / s);
		t.matrix[0][2] = pixman_double_to_fixed((iw - w / s) / 2);
		t.matrix[1][2] = pixman_double_to_fixed((ih - h / s) / 2);
	} else
		s = 1;
	pixman_image_set_transform(wall, &t);
	pixman_image_set_filter(wall, s == (int)s ? PIXMAN_FILTER_NEAREST : PIXMAN_FILTER_BILINEAR, NULL, 0);
	pixman_image_set_repeat(wall, s == 1 && iw <= 64 && ih <= 64 ? PIXMAN_REPEAT_NORMAL : PIXMAN_REPEAT_PAD);
	dst = pixman_image_create_bits(PIXMAN_x8r8g8b8, w, h, b->map, b->pitch);
	if (dst) {
		pixman_image_composite32(PIXMAN_OP_SRC, wall, NULL, dst, 0, 0, 0, 0, 0, 0, w, h);
		pixman_image_unref(dst);
	}
	wld_unmap(b);
	return target->bg = b;
}

/* dump first screen */
static void
snap(void)
{
	const char *dir = getenv("XDG_RUNTIME_DIR");
	char tmp[520], path[512];
	struct screen *screen;
	struct target *target;
	struct wld_buffer *b;
	FILE *f;

	if (!dir || snprintf(path, sizeof(path), "%s/snap.ppm", dir) >= (int)sizeof(path))
		return;
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	wl_list_for_each (screen, &hmc.screens, link) {
		if (!(target = target_get(screen)) || !(b = target->next_buffer) || !wld_map(b))
			continue;
		if ((f = fopen(tmp, "wb"))) {
			fprintf(f, "P6\n%u %u\n255\n", b->width, b->height);
			for (uint32_t y = 0; y < b->height; ++y) {
				uint32_t *row = (uint32_t *)((char *)b->map + y * b->pitch);
				for (uint32_t x = 0; x < b->width; ++x) {
					putc(row[x] >> 16 & 0xff, f);
					putc(row[x] >> 8 & 0xff, f);
					putc(row[x] & 0xff, f);
				}
			}
			if (fclose(f) == 0)
				rename(tmp, path);
		}
		wld_unmap(b);
		break;
	}
}

static void
handle_signal(int sig)
{
	char c = sig;
	int e = errno;

	write(sig_pipe[1], &c, 1);
	errno = e;
}

static int
handle_sig_pipe(int fd, uint32_t mask, void *data)
{
	char c;

	while (read(fd, &c, 1) == 1) {
		if (c == SIGUSR1)
			wall_load();
		else if (c == SIGUSR2)
			snap();
	}
	return 0;
}

/* usr1 wall, usr2 snap */
static void
signals_initialize(void)
{
	struct sigaction sa = {.sa_handler = handle_signal, .sa_flags = SA_RESTART};

	if (pipe2(sig_pipe, O_CLOEXEC | O_NONBLOCK) < 0)
		return;
	wl_event_loop_add_fd(hmc.event_loop, sig_pipe[0], WL_EVENT_READABLE, handle_sig_pipe, NULL);
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR1, &sa, NULL);
	sigaction(SIGUSR2, &sa, NULL);
}

static void
repaint_view(struct target *target, struct compositor_view *view, pixman_region32_t *damage)
{
	pixman_region32_t view_region, view_damage, border_damage;
	const struct hmc_rectangle *geom = &view->base.geometry, *target_geom = &target->view->geometry;

	if (!view->base.buffer)
		return;

	pixman_region32_init_rect(&view_region, geom->x, geom->y, geom->width, geom->height);
	pixman_region32_init_with_extents(&view_damage, &view->extents);
	pixman_region32_init(&border_damage);

	pixman_region32_intersect(&view_damage, &view_damage, damage);
	pixman_region32_subtract(&view_damage, &view_damage, &view->clip);
	pixman_region32_subtract(&border_damage, &view_damage, &view_region);
	pixman_region32_intersect(&view_damage, &view_damage, &view_region);

	pixman_region32_fini(&view_region);

	if (pixman_region32_not_empty(&view_damage)) {
		pixman_region32_translate(&view_damage, -geom->x, -geom->y);
		wld_copy_region(hmc.drm->renderer, view->buffer, geom->x - target_geom->x, geom->y - target_geom->y, &view_damage);
	}

	pixman_region32_fini(&view_damage);

	/* Draw border */
	if (pixman_region32_not_empty(&border_damage)) {
		pixman_region32_translate(&border_damage, -target_geom->x, -target_geom->y);
		wld_fill_region(hmc.drm->renderer, view->border.color, &border_damage);
	}

	pixman_region32_fini(&border_damage);
}

static void
renderer_repaint(struct target *target, pixman_region32_t *damage, pixman_region32_t *base_damage, struct wl_list *views)
{
	struct compositor_view *view;

	DEBUG("Rendering to target { x: %d, y: %d, w: %u, h: %u }\n",
	      target->view->geometry.x, target->view->geometry.y,
	      target->view->geometry.width, target->view->geometry.height);

	wld_set_target_surface(hmc.drm->renderer, target->surface);

	/* Paint wallpaper or black. */
	if (pixman_region32_not_empty(base_damage)) {
		struct wld_buffer *bg = target_bg(target);
		pixman_region32_translate(base_damage, -target->view->geometry.x, -target->view->geometry.y);
		if (bg)
			wld_copy_region(hmc.drm->renderer, bg, 0, 0, base_damage);
		else
			wld_fill_region(hmc.drm->renderer, 0xff000000, base_damage);
	}

	wl_list_for_each_reverse (view, views, link) {
		if (view->visible && view->base.screens & target->mask)
			repaint_view(target, view, damage);
	}

	wld_flush(hmc.drm->renderer);
}

static int
renderer_attach(struct compositor_view *view, struct wld_buffer *client_buffer)
{
	struct wld_buffer *buffer;
	bool was_proxy = view->buffer != view->base.buffer;
	bool needs_proxy = client_buffer && !(wld_capabilities(hmc.drm->renderer, client_buffer) & WLD_CAPABILITY_READ);
	bool resized = view->buffer && client_buffer && (view->buffer->width != client_buffer->width || view->buffer->height != client_buffer->height);

	if (client_buffer) {
		if (needs_proxy) {
			if (!was_proxy || resized) {
				DEBUG("Creating a proxy buffer\n");
				buffer = wld_create_buffer(hmc.drm->context, client_buffer->width, client_buffer->height, client_buffer->format, WLD_FLAG_MAP);

				if (!buffer)
					return -ENOMEM;
			} else {
				buffer = view->buffer;
			}
		} else {
			buffer = client_buffer;
		}
	} else {
		buffer = NULL;
	}

	if (view->buffer && ((!needs_proxy && was_proxy) || (needs_proxy && resized)))
		wld_buffer_unreference(view->buffer);

	view->buffer = buffer;

	return 0;
}

static void
renderer_flush_view(struct compositor_view *view)
{
	if (view->buffer == view->base.buffer)
		return;

	wld_set_target_buffer(hmc.shm->renderer, view->buffer);
	wld_copy_region(hmc.shm->renderer, view->base.buffer, 0, 0, &view->surface->state.damage);
	wld_flush(hmc.shm->renderer);
}

static void
damage_below_view(struct compositor_view *view)
{
	pixman_region32_t damage_below;

	pixman_region32_init_with_extents(&damage_below, &view->extents);
	pixman_region32_subtract(&damage_below, &damage_below, &view->clip);
	pixman_region32_union(&compositor.damage, &compositor.damage, &damage_below);
	pixman_region32_fini(&damage_below);
}

static void
damage_view(struct compositor_view *view)
{
	damage_below_view(view);
	view->border.damaged = true;
}

static void
update_extents(struct compositor_view *view)
{
	view->extents.x1 = view->base.geometry.x - view->border.width;
	view->extents.y1 = view->base.geometry.y - view->border.width;
	view->extents.x2 = view->base.geometry.x + view->base.geometry.width + view->border.width;
	view->extents.y2 = view->base.geometry.y + view->base.geometry.height + view->border.width;

	/* Damage border. */
	view->border.damaged = true;
}

static void
schedule_updates(uint32_t screens)
{
	if (compositor.scheduled_updates == 0)
		wl_event_loop_add_idle(hmc.event_loop, &perform_update, NULL);

	if (screens == -1) {
		struct screen *screen;

		screens = 0;
		wl_list_for_each (screen, &hmc.screens, link)
			screens |= screen_mask(screen);
	}

	compositor.scheduled_updates |= screens;
}

static bool
update(struct view *base)
{
	struct compositor_view *view = (void *)base;

	if (!hmc.active || !view->visible)
		return false;

	schedule_updates(view->base.screens);

	return true;
}

static int
attach(struct view *base, struct wld_buffer *buffer)
{
	struct compositor_view *view = (void *)base;
	pixman_box32_t old_extents;
	pixman_region32_t old, new, both;
	int ret;

	if ((ret = renderer_attach(view, buffer)) < 0)
		return ret;

	update(&view->base);

	if (view_set_size_from_buffer(&view->base, buffer)) {
		/* The view was resized. */
		old_extents = view->extents;
		update_extents(view);

		if (view->visible) {
			pixman_region32_init_with_extents(&old, &old_extents);
			pixman_region32_init_with_extents(&new, &view->extents);
			pixman_region32_init(&both);
			pixman_region32_intersect(&both, &old, &new);
			pixman_region32_union(&new, &old, &new);
			pixman_region32_subtract(&new, &new, &both);
			pixman_region32_subtract(&new, &new, &view->clip);
			pixman_region32_union(&compositor.damage, &compositor.damage, &new);
			pixman_region32_fini(&old);
			pixman_region32_fini(&new);
			pixman_region32_fini(&both);

			view_update_screens(&view->base);
			update(&view->base);
		}
	}

	return 0;
}

static bool
move(struct view *base, int32_t x, int32_t y)
{
	struct compositor_view *view = (void *)base;

	if (view->visible) {
		damage_below_view(view);
		update(&view->base);
	}

	if (view_set_position(&view->base, x, y)) {
		update_extents(view);

		if (view->visible) {
			pixman_region32_init(&view->clip);

			view_update_screens(&view->base);
			damage_below_view(view);
			update(&view->base);
		}
	}

	return true;
}

static const struct view_impl view_impl = {
	.update = update,
	.attach = attach,
	.move = move,
};

struct compositor_view *
compositor_create_view(struct surface *surface)
{
	struct compositor_view *view;

	view = malloc(sizeof(*view));

	if (!view)
		return NULL;

	view_initialize(&view->base, &view_impl);
	view->surface = surface;
	view->buffer = NULL;
	view->window = NULL;
	view->parent = NULL;
	view->visible = false;
	view->extents.x1 = 0;
	view->extents.y1 = 0;
	view->extents.x2 = 0;
	view->extents.y2 = 0;
	view->border.width = 0;
	view->border.color = 0x000000;
	view->border.damaged = false;
	pixman_region32_init(&view->clip);
	wl_signal_init(&view->destroy_signal);
	surface_set_view(surface, &view->base);
	view->layer = COMPOSITOR_LAYER_NORMAL;
	wl_list_insert(&compositor.views, &view->link);
	compositor_view_set_layer(view, COMPOSITOR_LAYER_NORMAL);

	return view;
}

void
compositor_sort_views(void)
{
	struct compositor_view *view, *tmp;
	struct wl_list sorted;
	int layer;

	wl_list_init(&sorted);
	for (layer = COMPOSITOR_LAYER_OVERLAY; layer >= COMPOSITOR_LAYER_BACKGROUND; --layer) {
		wl_list_for_each_safe (view, tmp, &compositor.views, link) {
			if (view->layer == (uint32_t)layer) {
				wl_list_remove(&view->link);
				wl_list_insert(sorted.prev, &view->link);
			}
		}
	}
	wl_list_insert_list(&compositor.views, &sorted);
}

void
compositor_view_set_layer(struct compositor_view *view, uint32_t layer)
{
	struct wl_list *pos = &compositor.views;
	struct compositor_view *other;

	view->layer = layer;
	wl_list_remove(&view->link);
	wl_list_for_each (other, &compositor.views, link) {
		if (other->layer <= layer)
			break;
		pos = &other->link;
	}
	wl_list_insert(pos, &view->link);
	if (view->visible)
		damage_below_view(view);
}

void
compositor_view_destroy(struct compositor_view *view)
{
	wl_signal_emit(&view->destroy_signal, NULL);
	compositor_view_hide(view);
	surface_set_view(view->surface, NULL);
	view_finalize(&view->base);
	pixman_region32_fini(&view->clip);
	wl_list_remove(&view->link);
	free(view);
}

struct compositor_view *
compositor_view(struct view *view)
{
	return view->impl == &view_impl ? (struct compositor_view *)view : NULL;
}

void
compositor_view_set_parent(struct compositor_view *view, struct compositor_view *parent)
{
	view->parent = view;

	if (parent->visible)
		compositor_view_show(view);
	else
		compositor_view_hide(view);
}

void
compositor_view_show(struct compositor_view *view)
{
	struct compositor_view *other;

	if (view->visible)
		return;

	view->visible = true;
	view_update_screens(&view->base);

	pixman_region32_clear(&view->clip);
	damage_view(view);
	update(&view->base);

	wl_list_for_each (other, &compositor.views, link) {
		if (other->parent == view)
			compositor_view_show(other);
	}
}

void
compositor_view_hide(struct compositor_view *view)
{
	struct compositor_view *other;

	if (!view->visible)
		return;

	update(&view->base);
	damage_below_view(view);

	view_set_screens(&view->base, 0);
	view->visible = false;

	wl_list_for_each (other, &compositor.views, link) {
		if (other->parent == view)
			compositor_view_hide(other);
	}
}

void
compositor_view_set_border_width(struct compositor_view *view, uint32_t width)
{
	if (view->border.width == width)
		return;

	view->border.width = width;
	view->border.damaged = true;

	update_extents(view);
	update(&view->base);
}

void
compositor_view_set_border_color(struct compositor_view *view, uint32_t color)
{
	if (view->border.color == color)
		return;

	view->border.color = color;
	view->border.damaged = true;

	update(&view->base);
}

static void
calculate_damage(void)
{
	struct compositor_view *view;
	struct hmc_rectangle *geom;
	pixman_region32_t surface_opaque, *surface_damage;

	pixman_region32_clear(&compositor.opaque);
	pixman_region32_init(&surface_opaque);

	wl_list_for_each (view, &compositor.views, link) {
		if (!view->visible)
			continue;

		geom = &view->base.geometry;

		pixman_region32_copy(&view->clip, &compositor.opaque);

		pixman_region32_copy(&surface_opaque, &view->surface->state.opaque);
		pixman_region32_translate(&surface_opaque, geom->x, geom->y);

		pixman_region32_union(&compositor.opaque, &compositor.opaque, &surface_opaque);

		surface_damage = &view->surface->state.damage;

		if (pixman_region32_not_empty(surface_damage)) {
			renderer_flush_view(view);

			pixman_region32_translate(surface_damage, geom->x, geom->y);

			pixman_region32_union(&compositor.damage, &compositor.damage, surface_damage);
			pixman_region32_clear(surface_damage);
		}

		if (view->border.damaged) {
			pixman_region32_t border_region, view_region;

			pixman_region32_init_with_extents(&border_region, &view->extents);
			pixman_region32_init_rect(&view_region, geom->x, geom->y, geom->width, geom->height);

			pixman_region32_subtract(&border_region, &border_region, &view_region);

			pixman_region32_union(&compositor.damage, &compositor.damage, &border_region);

			pixman_region32_fini(&border_region);
			pixman_region32_fini(&view_region);

			view->border.damaged = false;
		}
	}

	pixman_region32_fini(&surface_opaque);
}

static void
update_screen(struct screen *screen)
{
	struct target *target;
	const struct hmc_rectangle *geom = &screen->base.geometry;
	pixman_region32_t damage, *total_damage;

	if (!(compositor.scheduled_updates & screen_mask(screen)))
		return;

	if (!(target = target_get(screen)))
		return;

	pixman_region32_init(&damage);
	pixman_region32_intersect_rect(&damage, &compositor.damage, geom->x, geom->y, geom->width, geom->height);
	pixman_region32_translate(&damage, -geom->x, -geom->y);
	total_damage = wld_surface_damage(target->surface, &damage);

	if (compositor.pending_flips & screen_mask(screen)) {
		pixman_region32_fini(&damage);
		return;
	}

	pixman_region32_t base_damage, cursor_damage;
	pixman_region32_init(&cursor_damage);
	pixman_region32_copy(&cursor_damage, total_damage);
	pixman_region32_copy(&damage, total_damage);
	pixman_region32_translate(&damage, geom->x, geom->y);
	pixman_region32_init(&base_damage);
	pixman_region32_subtract(&base_damage, &damage, &compositor.opaque);
	renderer_repaint(target, &damage, &base_damage, &compositor.views);
	pixman_region32_fini(&damage);
	pixman_region32_fini(&base_damage);

	int ret = target_swap_buffers(target, screen, &cursor_damage);
	pixman_region32_fini(&cursor_damage);
	switch (ret) {
	case -EACCES:
		hmc_deactivate();
		break;
	case 0:
		compositor.pending_flips |= screen_mask(screen);
		break;
	}
}

static void
perform_update(void *data)
{
	struct screen *screen;
	uint32_t updates = compositor.scheduled_updates & ~compositor.pending_flips;

	if (!hmc.active || !updates)
		return;

	DEBUG("Performing update\n");

	compositor.updating = true;
	compositor_sort_views();
	calculate_damage();

	wl_list_for_each (screen, &hmc.screens, link)
		update_screen(screen);

	pixman_region32_clear(&compositor.damage);
	compositor.scheduled_updates &= ~updates;
	compositor.updating = false;
}

bool
handle_motion(struct pointer_handler *handler, uint32_t time, wl_fixed_t fx, wl_fixed_t fy)
{
	struct compositor_view *view;
	bool found = false;
	int32_t x = wl_fixed_to_int(fx), y = wl_fixed_to_int(fy);
	struct hmc_rectangle *geom;

	if (hmc.seat->pointer->buttons.size > 0)
		return false;

	compositor_sort_views();
	wl_list_for_each (view, &compositor.views, link) {
		if (!view->visible)
			continue;
		geom = &view->base.geometry;
		if (rectangle_contains_point(geom, x, y)) {
			if (pixman_region32_contains_point(&view->surface->state.input, x - geom->x, y - geom->y, NULL)) {
				found = true;
				break;
			}
		}
	}

	pointer_set_focus(hmc.seat->pointer, found ? view : NULL);

	return false;
}

static void
handle_terminate(void *data, uint32_t time, uint32_t value, uint32_t state)
{
	if (state == WL_KEYBOARD_KEY_STATE_PRESSED)
		wl_display_terminate(hmc.display);
}

static void
handle_switch_vt(void *data, uint32_t time, uint32_t value, uint32_t state)
{
	uint8_t vt = value - XKB_KEY_XF86Switch_VT_1 + 1;

	if (state == WL_KEYBOARD_KEY_STATE_PRESSED)
		launch_activate_vt(vt);
}

static void
handle_hmc_event(struct wl_listener *listener, void *data)
{
	struct event *event = data;

	switch (event->type) {
	case HMC_EVENT_ACTIVATED:
		schedule_updates(-1);
		break;
	case HMC_EVENT_DEACTIVATED:
		compositor.scheduled_updates = 0;
		break;
	}
}

static void
create_surface(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	struct surface *surface;

	/* Initialize surface. */
	surface = surface_new(client, wl_resource_get_version(resource), id);

	if (!surface) {
		wl_resource_post_no_memory(resource);
		return;
	}

	wl_signal_emit(&hmc_compositor.signal.new_surface, surface);
}

static void
create_region(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	if (!region_new(client, wl_resource_get_version(resource), id))
		wl_resource_post_no_memory(resource);
}

static const struct wl_compositor_interface compositor_impl = {
	.create_surface = create_surface,
	.create_region = create_region,
};

static void
bind_compositor(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *resource;

	resource = wl_resource_create(client, &wl_compositor_interface, version, id);
	if (!resource) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(resource, &compositor_impl, NULL, NULL);
}

bool
compositor_initialize(void)
{
	struct screen *screen;
	uint32_t keysym;

	compositor.global = wl_global_create(hmc.display, &wl_compositor_interface, 4, NULL, &bind_compositor);

	if (!compositor.global)
		return false;

	compositor.scheduled_updates = 0;
	compositor.pending_flips = 0;
	compositor.updating = false;
	pixman_region32_init(&compositor.damage);
	pixman_region32_init(&compositor.opaque);
	wl_list_init(&compositor.views);
	wl_signal_init(&hmc_compositor.signal.new_surface);
	compositor.hmc_listener.notify = &handle_hmc_event;
	wl_signal_add(&hmc.event_signal, &compositor.hmc_listener);

	wl_list_for_each (screen, &hmc.screens, link)
		target_new(screen);
	signals_initialize();
	wall_load();
	if (hmc.active)
		schedule_updates(-1);

	hmc_add_binding(HMC_BINDING_KEY, HMC_MOD_CTRL | HMC_MOD_ALT, XKB_KEY_BackSpace, &handle_terminate, NULL);

	for (keysym = XKB_KEY_XF86Switch_VT_1; keysym <= XKB_KEY_XF86Switch_VT_12; ++keysym)
		hmc_add_binding(HMC_BINDING_KEY, HMC_MOD_ANY, keysym, &handle_switch_vt, NULL);

	return true;
}

void
compositor_finalize(void)
{
	pixman_region32_fini(&compositor.damage);
	pixman_region32_fini(&compositor.opaque);
	wl_global_destroy(compositor.global);
}
