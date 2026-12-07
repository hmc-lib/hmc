#ifndef HMC_H
#define HMC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct libinput_device;
struct wl_display;
struct wl_event_loop;

struct hmc_rectangle {
	int32_t x, y;
	uint32_t width, height;
};

struct hmc_screen_handler {
	void (*destroy)(void *data);

	void (*geometry_changed)(void *data);

	void (*usable_geometry_changed)(void *data);

	void (*entered)(void *data);
};

struct hmc_screen {
	struct hmc_rectangle geometry;

	struct hmc_rectangle usable_geometry;
};

void hmc_screen_set_handler(struct hmc_screen *screen, const struct hmc_screen_handler *handler, void *data);

struct hmc_window_handler {
	void (*destroy)(void *data);

	void (*title_changed)(void *data);

	void (*app_id_changed)(void *data);

	void (*parent_changed)(void *data);

	void (*entered)(void *data);

	void (*move)(void *data);

	void (*resize)(void *data);
};

struct hmc_window {
	char *title;
	char *app_id;

	struct hmc_window *parent;
};

void hmc_window_set_handler(struct hmc_window *window, const struct hmc_window_handler *handler, void *data);

void hmc_window_close(struct hmc_window *window);

void hmc_window_show(struct hmc_window *window);

void hmc_window_hide(struct hmc_window *window);

void hmc_window_focus(struct hmc_window *window);

void hmc_window_set_stacked(struct hmc_window *window);

void hmc_window_set_tiled(struct hmc_window *window);

void hmc_window_set_fullscreen(struct hmc_window *window, struct hmc_screen *screen);

void hmc_window_set_position(struct hmc_window *window, int32_t x, int32_t y);

void hmc_window_set_size(struct hmc_window *window, uint32_t width, uint32_t height);

void hmc_window_set_geometry(struct hmc_window *window, const struct hmc_rectangle *geometry);

void hmc_window_set_border(struct hmc_window *window, uint32_t color, uint32_t width);

void hmc_window_begin_move(struct hmc_window *window);

/* pointer, global coords */
void hmc_pointer_position(int32_t *x, int32_t *y);

void hmc_window_end_move(struct hmc_window *window);

enum {
	HMC_WINDOW_EDGE_AUTO = 0,
	HMC_WINDOW_EDGE_TOP = (1 << 0),
	HMC_WINDOW_EDGE_BOTTOM = (1 << 1),
	HMC_WINDOW_EDGE_LEFT = (1 << 2),
	HMC_WINDOW_EDGE_RIGHT = (1 << 3)
};

void hmc_window_begin_resize(struct hmc_window *window, uint32_t edges);

void hmc_window_end_resize(struct hmc_window *window);

enum {
	HMC_MOD_CTRL = 1 << 0,
	HMC_MOD_ALT = 1 << 1,
	HMC_MOD_LOGO = 1 << 2,
	HMC_MOD_SHIFT = 1 << 3,
	HMC_MOD_ANY = ~0
};

enum hmc_binding_type {
	HMC_BINDING_KEY,
	HMC_BINDING_BUTTON,
};

typedef void (*hmc_binding_handler)(void *data, uint32_t time, uint32_t value, uint32_t state);

int hmc_add_binding(enum hmc_binding_type type, uint32_t modifiers, uint32_t value, hmc_binding_handler handler, void *data);
/* removes every binding; safe to call from a binding handler */
void hmc_clear_bindings(void);

struct hmc_manager {
	void (*new_screen)(struct hmc_screen *screen);

	void (*new_window)(struct hmc_window *window);

	void (*new_device)(struct libinput_device *device);

	void (*activate)(void);

	void (*deactivate)(void);
};

bool hmc_initialize(struct wl_display *display, struct wl_event_loop *event_loop, const struct hmc_manager *manager);

void hmc_finalize(void);

#ifdef __cplusplus
}
#endif

#endif

