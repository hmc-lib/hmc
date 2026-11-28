#include "util.h"

#include <wayland-server.h>

pixman_box32_t infinite_extents = {
	.x1 = INT32_MIN, .y1 = INT32_MIN,
	.x2 = INT32_MAX, .y2 = INT32_MAX,
};

void
remove_resource(struct wl_resource *resource)
{
	wl_list_remove(wl_resource_get_link(resource));
}

void
destroy_resource(struct wl_client *client, struct wl_resource *resource)
{
	wl_resource_destroy(resource);
}
