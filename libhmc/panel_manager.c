#include "panel_manager.h"
#include "internal.h"
#include "panel.h"

#include <wayland-server.h>
#include "hmc-server-protocol.h"

static void
create_panel(struct wl_client *client, struct wl_resource *resource, uint32_t id, struct wl_resource *surface_resource)
{
	struct surface *surface = wl_resource_get_user_data(surface_resource);

	if (!panel_new(client, wl_resource_get_version(resource), id, surface))
		wl_client_post_no_memory(client);
}

static const struct hmc_panel_manager_interface panel_manager_impl = {
	.create_panel = create_panel,
};

static void
bind_panel_manager(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *resource;

	resource = wl_resource_create(client, &hmc_panel_manager_interface, version, id);
	if (!resource) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(resource, &panel_manager_impl, NULL, NULL);
}

struct wl_global *
panel_manager_create(struct wl_display *display)
{
	return wl_global_create(display, &hmc_panel_manager_interface, 1, NULL, &bind_panel_manager);
}
