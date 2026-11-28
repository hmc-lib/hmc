#include "kde_decoration.h"
#include "util.h"

#include <wayland-server.h>
#include "server-decoration-server-protocol.h"

static void
request_mode(struct wl_client *client, struct wl_resource *resource, uint32_t mode)
{
	org_kde_kwin_server_decoration_send_mode(resource, mode);
}

static const struct org_kde_kwin_server_decoration_interface decoration_impl = {
	.release = destroy_resource,
	.request_mode = request_mode,
};

static void
create(struct wl_client *client, struct wl_resource *resource, uint32_t id, struct wl_resource *toplevel_resource)
{
	struct wl_resource *decoration;

	decoration = wl_resource_create(client, &org_kde_kwin_server_decoration_interface, wl_resource_get_version(resource), id);
	if (!decoration) {
		wl_resource_post_no_memory(resource);
		return;
	}
	wl_resource_set_implementation(decoration, &decoration_impl, NULL, NULL);
	org_kde_kwin_server_decoration_send_mode(decoration, ORG_KDE_KWIN_SERVER_DECORATION_MANAGER_MODE_SERVER);
}

static const struct org_kde_kwin_server_decoration_manager_interface decoration_manager_impl = {
	.create = create,
};

static void
bind_decoration_manager(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *resource;

	resource = wl_resource_create(client, &org_kde_kwin_server_decoration_manager_interface, version, id);
	if (!resource) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(resource, &decoration_manager_impl, NULL, NULL);
	org_kde_kwin_server_decoration_manager_send_default_mode(resource, ORG_KDE_KWIN_SERVER_DECORATION_MANAGER_MODE_SERVER);
}

struct wl_global *
kde_decoration_manager_create(struct wl_display *display)
{
	return wl_global_create(display, &org_kde_kwin_server_decoration_manager_interface, 1, NULL, &bind_decoration_manager);
}
