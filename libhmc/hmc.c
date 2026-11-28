#include "hmc.h"
#include "bindings.h"
#include "compositor.h"
#include "data_device_manager.h"
#include "drm.h"
#include "event.h"
#include "internal.h"
#include "launch.h"
#include "kde_decoration.h"
#include "keyboard.h"
#include "panel_manager.h"
#include "layer_shell.h"
#include "pointer.h"
#include "screen.h"
#include "seat.h"
#include "shell.h"
#include "shm.h"
#include "subcompositor.h"
#include "util.h"
#include "window.h"
#include "xdg_decoration.h"
#include "xdg_output.h"
#include "xdg_shell.h"
#ifdef ENABLE_XWAYLAND
# include "xserver.h"
#endif

extern struct hmc_launch hmc_launch;
extern const struct hmc_bindings hmc_bindings;
extern struct hmc_compositor hmc_compositor;
extern struct hmc_drm hmc_drm;
#ifdef ENABLE_XWAYLAND
extern struct hmc_xserver hmc_xserver;
#endif

extern struct pointer_handler screens_pointer_handler;

struct hmc hmc = {
	.bindings = &hmc_bindings,
	.compositor = &hmc_compositor,
	.drm = &hmc_drm,
#ifdef ENABLE_XWAYLAND
	.xserver = &hmc_xserver,
#endif
};

static void
setup_compositor(void)
{
	pixman_region32_t pointer_region;
	struct screen *screen;
	struct hmc_rectangle *geom;

	wl_list_insert(&hmc.seat->keyboard->handlers, &hmc.bindings->keyboard_handler->link);
	wl_list_insert(&hmc.seat->pointer->handlers, &hmc.bindings->pointer_handler->link);
	wl_list_insert(&hmc.seat->pointer->handlers, &hmc.compositor->pointer_handler->link);
	wl_list_insert(&hmc.seat->pointer->handlers, &screens_pointer_handler.link);
	wl_signal_add(&hmc.seat->pointer->focus.event_signal, &window_enter_listener);

	/* Calculate pointer region */
	pixman_region32_init(&pointer_region);

	wl_list_for_each (screen, &hmc.screens, link) {
		geom = &screen->base.geometry;
		pixman_region32_union_rect(&pointer_region, &pointer_region, geom->x, geom->y, geom->width, geom->height);
	}

	pointer_set_region(hmc.seat->pointer, &pointer_region);
	pixman_region32_fini(&pointer_region);
}

void
hmc_activate(void)
{
	hmc.active = true;
	send_event(&hmc.event_signal, HMC_EVENT_ACTIVATED, NULL);
	if (hmc.manager->activate)
		hmc.manager->activate();
}

void
hmc_deactivate(void)
{
	hmc.active = false;
	send_event(&hmc.event_signal, HMC_EVENT_DEACTIVATED, NULL);
	if (hmc.manager->deactivate)
		hmc.manager->deactivate();
}

EXPORT bool
hmc_initialize(struct wl_display *display, struct wl_event_loop *event_loop, const struct hmc_manager *manager)
{
	hmc.display = display;
	hmc.event_loop = event_loop ? event_loop : wl_display_get_event_loop(display);
	hmc.manager = manager;
	const char *default_seat = "seat0";
	wl_signal_init(&hmc.event_signal);

	if (!launch_initialize()) {
		ERROR("Could not connect to hmc-launch\n");
		goto error0;
	}

	if (!drm_initialize()) {
		ERROR("Could not initialize DRM\n");
		goto error1;
	}

	hmc.shm = shm_create(display);
	if (!hmc.shm) {
		ERROR("Could not initialize SHM\n");
		goto error2;
	}

	if (!bindings_initialize()) {
		ERROR("Could not initialize bindings\n");
		goto error3;
	}

	hmc.subcompositor = subcompositor_create(display);
	if (!hmc.subcompositor) {
		ERROR("Could not initialize subcompositor\n");
		goto error4;
	}

	if (!screens_initialize()) {
		ERROR("Could not initialize screens\n");
		goto error5;
	}

	if (!compositor_initialize()) {
		ERROR("Could not initialize compositor\n");
		goto error6;
	}

	hmc.data_device_manager = data_device_manager_create(display);
	if (!hmc.data_device_manager) {
		ERROR("Could not initialize data device manager\n");
		goto error7;
	}

	hmc.seat = seat_create(display, default_seat);
	if (!hmc.seat) {
		ERROR("Could not initialize seat\n");
		goto error8;
	}

	hmc.shell = shell_create(display);
	if (!hmc.shell) {
		ERROR("Could not initialize shell\n");
		goto error9;
	}

	hmc.xdg_shell = xdg_shell_create(display);
	if (!hmc.xdg_shell) {
		ERROR("Could not initialize XDG shell\n");
		goto error10;
	}

	hmc.xdg_decoration_manager = xdg_decoration_manager_create(display);
	if (!hmc.xdg_decoration_manager) {
		ERROR("Could not initialize XDG decoration manager\n");
		goto error11;
	}

	hmc.kde_decoration_manager = kde_decoration_manager_create(display);
	if (!hmc.kde_decoration_manager) {
		ERROR("Could not initialize KDE decoration manager\n");
		goto error12;
	}

	hmc.panel_manager = panel_manager_create(display);
	if (!hmc.panel_manager) {
		ERROR("Could not initialize panel manager\n");
		goto error13;
	}

	hmc.layer_shell = layer_shell_create(display);
	hmc.xdg_output_manager = xdg_output_manager_create(display);
	if (!hmc.xdg_output_manager) {
		ERROR("Could not initialize XDG output manager\n");
		goto error14;
	}

#ifdef ENABLE_XWAYLAND
	if (!xserver_initialize()) {
		ERROR("Could not initialize xwayland\n");
		goto error15;
	}
#endif

	setup_compositor();

	return true;

#ifdef ENABLE_XWAYLAND
error15:
	wl_global_destroy(hmc.xdg_output_manager);
#endif
error14:
	wl_global_destroy(hmc.panel_manager);
	if (hmc.layer_shell)
		wl_global_destroy(hmc.layer_shell);
error13:
	wl_global_destroy(hmc.kde_decoration_manager);
error12:
	wl_global_destroy(hmc.xdg_decoration_manager);
error11:
	wl_global_destroy(hmc.xdg_shell);
error10:
	wl_global_destroy(hmc.shell);
error9:
	seat_destroy(hmc.seat);
error8:
	wl_global_destroy(hmc.data_device_manager);
error7:
	compositor_finalize();
error6:
	screens_finalize();
error5:
	wl_global_destroy(hmc.subcompositor);
error4:
	bindings_finalize();
error3:
	shm_destroy(hmc.shm);
error2:
	drm_finalize();
error1:
	launch_finalize();
error0:
	return false;
}

EXPORT void
hmc_finalize(void)
{
#ifdef ENABLE_XWAYLAND
	xserver_finalize();
#endif
	wl_global_destroy(hmc.xdg_output_manager);
	wl_global_destroy(hmc.panel_manager);
	if (hmc.layer_shell)
		wl_global_destroy(hmc.layer_shell);
	wl_global_destroy(hmc.xdg_decoration_manager);
	wl_global_destroy(hmc.xdg_shell);
	wl_global_destroy(hmc.shell);
	seat_destroy(hmc.seat);
	wl_global_destroy(hmc.data_device_manager);
	compositor_finalize();
	screens_finalize();
	bindings_finalize();
	shm_destroy(hmc.shm);
	drm_finalize();
	launch_finalize();
}
