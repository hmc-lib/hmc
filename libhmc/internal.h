#ifndef HMC_INTERNAL_H
#define HMC_INTERNAL_H

#include <wayland-server.h>
#include <stdbool.h>

enum {
	HMC_EVENT_ACTIVATED,
	HMC_EVENT_DEACTIVATED,
};

struct hmc {
	struct wl_display *display;
	struct wl_event_loop *event_loop;
	const struct hmc_manager *manager;
	struct wl_signal event_signal;
	bool active;

	struct hmc_seat *seat;
	const struct hmc_bindings *const bindings;
	struct wl_list screens;
	struct hmc_compositor *const compositor;
	struct hmc_shm *shm;
	struct hmc_drm *const drm;
	struct wl_global *data_device_manager;
	struct wl_global *kde_decoration_manager;
	struct wl_global *layer_shell;
	struct wl_global *panel_manager;
	struct wl_global *shell;
	struct wl_global *subcompositor;
	struct wl_global *xdg_decoration_manager;
	struct wl_global *xdg_output_manager;
	struct wl_global *xdg_shell;

#ifdef ENABLE_XWAYLAND
	const struct hmc_xserver *const xserver;
#endif
};

extern struct hmc hmc;

void hmc_activate(void);
void hmc_deactivate(void);

#endif
