#include "data.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-server.h>

struct data {
	struct wl_array mime_types;
	struct wl_resource *source;
	struct wl_list offers;
};

static void
offer_accept(struct wl_client *client, struct wl_resource *offer, uint32_t serial, const char *mime_type)
{
	struct data *data = wl_resource_get_user_data(offer);

	if (!data)
		return;

	wl_data_source_send_target(data->source, mime_type);
}

static void
offer_receive(struct wl_client *client, struct wl_resource *offer, const char *mime_type, int fd)
{
	struct data *data = wl_resource_get_user_data(offer);

	if (!data)
		return;

	wl_data_source_send_send(data->source, mime_type, fd);
	close(fd);
}

static void
offer_finish(struct wl_client *client, struct wl_resource *offer)
{
	/* TODO: Implement */
}

static void
offer_set_actions(struct wl_client *client, struct wl_resource *offer, uint32_t dnd_actions, uint32_t preferred_action)
{
	/* TODO: Implement */
}

static const struct wl_data_offer_interface data_offer_impl = {
	.accept = offer_accept,
	.receive = offer_receive,
	.destroy = destroy_resource,
	.finish = offer_finish,
	.set_actions = offer_set_actions,
};

static void
source_offer(struct wl_client *client, struct wl_resource *source, const char *mime_type)
{
	struct data *data = wl_resource_get_user_data(source);
	char *s, **dst;

	s = strdup(mime_type);
	if (!s)
		goto error0;
	dst = wl_array_add(&data->mime_types, sizeof(*dst));
	if (!dst)
		goto error1;
	*dst = s;
	return;

error1:
	free(s);
error0:
	wl_resource_post_no_memory(source);
}

static void
source_set_actions(struct wl_client *client, struct wl_resource *resource, uint32_t dnd_actions)
{
	/* TODO: Implement */
}

static const struct wl_data_source_interface data_source_impl = {
	.offer = source_offer,
	.destroy = destroy_resource,
	.set_actions = source_set_actions,
};

static void
data_destroy(struct wl_resource *source)
{
	struct data *data = wl_resource_get_user_data(source);
	struct wl_resource *offer;
	char **mime_type;

	wl_array_for_each (mime_type, &data->mime_types)
		free(*mime_type);
	wl_array_release(&data->mime_types);

	wl_resource_for_each (offer, &data->offers) {
		wl_resource_set_user_data(offer, NULL);
		wl_resource_set_destructor(offer, NULL);
	}

	free(data);
}

struct wl_resource *
data_source_new(struct wl_client *client, uint32_t version, uint32_t id)
{
	struct data *data;

	data = malloc(sizeof(*data));
	if (!data)
		goto error0;
	wl_array_init(&data->mime_types);
	wl_list_init(&data->offers);

	data->source = wl_resource_create(client, &wl_data_source_interface, version, id);
	if (!data->source)
		goto error1;
	wl_resource_set_implementation(data->source, &data_source_impl, data, &data_destroy);

	return data->source;

error1:
	free(data);
error0:
	return NULL;
}

struct wl_resource *
data_offer_new(struct wl_client *client, struct wl_resource *source, uint32_t version)
{
	struct data *data = wl_resource_get_user_data(source);
	struct wl_resource *offer;

	offer = wl_resource_create(client, &wl_data_offer_interface, version, 0);
	if (!offer)
		return NULL;
	wl_resource_set_implementation(offer, &data_offer_impl, data, &remove_resource);
	wl_list_insert(&data->offers, wl_resource_get_link(offer));

	return offer;
}

void
data_send_mime_types(struct wl_resource *source, struct wl_resource *offer)
{
	struct data *data = wl_resource_get_user_data(source);
	char **mime_type;

	wl_array_for_each (mime_type, &data->mime_types)
		wl_data_offer_send_offer(offer, *mime_type);
}
