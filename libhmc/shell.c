#include "shell.h"
#include "internal.h"
#include "shell_surface.h"

#include <wayland-server.h>

static void
get_shell_surface(struct wl_client *client, struct wl_resource *resource, uint32_t id, struct wl_resource *surface_resource)
{
	struct surface *surface = wl_resource_get_user_data(surface_resource);
	struct shell_surface *shell_surface;

	shell_surface = shell_surface_new(client, wl_resource_get_version(resource), id, surface);

	if (!shell_surface)
		wl_resource_post_no_memory(resource);
}

static const struct wl_shell_interface shell_implementation = {
	.get_shell_surface = get_shell_surface,
};

static void
bind_shell(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *resource;

	resource = wl_resource_create(client, &wl_shell_interface, version, id);
	if (!resource) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(resource, &shell_implementation, NULL, NULL);
}

struct wl_global *
shell_create(struct wl_display *display)
{
	return wl_global_create(display, &wl_shell_interface, 1, NULL, &bind_shell);
}
