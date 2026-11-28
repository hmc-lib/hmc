#include "hmc.h"
#include "internal.h"
#include "subcompositor.h"
#include "subsurface.h"
#include "util.h"

static void
get_subsurface(struct wl_client *client, struct wl_resource *resource,
               uint32_t id, struct wl_resource *surface_resource, struct wl_resource *parent_resource)
{
	struct subsurface *subsurface;

	subsurface = subsurface_new(client, wl_resource_get_version(resource), id);

	if (!subsurface) {
		wl_resource_post_no_memory(resource);
		return;
	}
}

static const struct wl_subcompositor_interface subcompositor_impl = {
	.destroy = destroy_resource,
	.get_subsurface = get_subsurface,
};

static void
bind_subcompositor(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *resource;

	resource = wl_resource_create(client, &wl_subcompositor_interface, version, id);
	if (!resource) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(resource, &subcompositor_impl, NULL, NULL);
}

struct wl_global *
subcompositor_create(struct wl_display *display)
{
	return wl_global_create(display, &wl_subcompositor_interface, 1, NULL, &bind_subcompositor);
}
