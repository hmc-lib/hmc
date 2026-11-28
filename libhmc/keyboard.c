#include "hmc.h"
#include "compositor.h"
#include "internal.h"
#include "keyboard.h"
#include "surface.h"
#include "util.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

static const int repeat_delay = 500, repeat_rate = 40;

static void
enter(struct input_focus_handler *handler, struct wl_list *resources, struct compositor_view *view)
{
	struct keyboard *keyboard = wl_container_of(handler, keyboard, focus_handler);
	struct keyboard_modifier_state *state = &keyboard->modifier_state;
	struct wl_resource *resource;
	uint32_t serial;

	serial = wl_display_next_serial(hmc.display);
	wl_resource_for_each (resource, resources) {
		wl_keyboard_send_modifiers(resource, serial, state->depressed, state->locked, state->latched, state->group);
		wl_keyboard_send_enter(resource, serial, view->surface->resource, &keyboard->client_keys);
	}
}

static void
leave(struct input_focus_handler *handler, struct wl_list *resources, struct compositor_view *view)
{
	struct wl_resource *resource;
	uint32_t serial;

	serial = wl_display_next_serial(hmc.display);
	wl_resource_for_each (resource, resources)
		wl_keyboard_send_leave(resource, serial, view->surface->resource);
}

static bool
client_handle_key(struct keyboard *keyboard, uint32_t time, struct key *key, uint32_t state)
{
	uint32_t *value;
	struct wl_resource *resource;

	if (state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		if (!(value = wl_array_add(&keyboard->client_keys, sizeof(*value))))
			return false;

		*value = key->press.value;
	} else {
		wl_array_for_each (value, &keyboard->client_keys) {
			if (*value == key->press.value) {
				array_remove(&keyboard->client_keys, value, sizeof(*value));
				break;
			}
		}
	}

	wl_resource_for_each (resource, &keyboard->focus.active)
		wl_keyboard_send_key(resource, key->press.serial, time, key->press.value, state);
	return true;
}

static bool
client_handle_modifiers(struct keyboard *keyboard, const struct keyboard_modifier_state *state)
{
	struct wl_resource *resource;
	uint32_t serial;

	if (wl_list_empty(&keyboard->focus.active))
		return false;

	serial = wl_display_next_serial(hmc.display);
	wl_resource_for_each (resource, &keyboard->focus.active)
		wl_keyboard_send_modifiers(resource, serial, state->depressed, state->locked, state->latched, state->group);
	return true;
}

static bool
update_keymap(struct xkb *xkb)
{
	char keymap_path[PATH_MAX];
	const char *keymap_directory;
	char *keymap_string;
	int ret;

	if (!(keymap_directory = getenv("XDG_RUNTIME_DIR")))
		keymap_directory = "/tmp";

	xkb->indices.ctrl = xkb_keymap_mod_get_index(xkb->keymap.map, XKB_MOD_NAME_CTRL);
	xkb->indices.alt = xkb_keymap_mod_get_index(xkb->keymap.map, XKB_MOD_NAME_ALT);
	xkb->indices.super = xkb_keymap_mod_get_index(xkb->keymap.map, XKB_MOD_NAME_LOGO);
	xkb->indices.shift = xkb_keymap_mod_get_index(xkb->keymap.map, XKB_MOD_NAME_SHIFT);

	keymap_string = xkb_keymap_get_as_string(xkb->keymap.map, XKB_KEYMAP_FORMAT_TEXT_V1);

	if (!keymap_string) {
		WARNING("Could not get XKB keymap as a string\n");
		goto error0;
	}

	ret = snprintf(keymap_path, sizeof(keymap_path), "%s/hmc-xkb-keymap-XXXXXX", keymap_directory);
	if (ret < 0 || (size_t)ret >= sizeof(keymap_path)) {
		WARNING("Could not determine XKB keymap path\n");
		goto error1;
	}

	xkb->keymap.size = strlen(keymap_string) + 1;
	xkb->keymap.fd = mkostemp(keymap_path, O_CLOEXEC);

	if (xkb->keymap.fd == -1) {
		WARNING("Could not create XKB keymap file\n");
		goto error1;
	}

	unlink(keymap_path);

	if (ftruncate(xkb->keymap.fd, xkb->keymap.size) != 0) {
		WARNING("Could not resize XKB keymap file\n");
		goto error2;
	}
#if defined(_POSIX_ADVISORY_INFO) && _POSIX_ADVISORY_INFO >= 0
	int err;
	if ((err = posix_fallocate(xkb->keymap.fd, 0, xkb->keymap.size)) != 0 && err != ENOTSUP && err != EOPNOTSUPP) {
		WARNING("Could not allocate XKB keymap file\n");
		goto error2;
	}
#endif

	xkb->keymap.area = mmap(NULL, xkb->keymap.size, PROT_READ | PROT_WRITE, MAP_SHARED, xkb->keymap.fd, 0);

	if (xkb->keymap.area == MAP_FAILED) {
		WARNING("Could not mmap XKB keymap string\n");
		goto error2;
	}

	strcpy(xkb->keymap.area, keymap_string);
	free(keymap_string);

	return true;

error2:
	close(xkb->keymap.fd);
error1:
	free(keymap_string);
error0:
	return false;
}

struct keyboard *
keyboard_create(struct xkb_rule_names *names)
{
	struct keyboard *keyboard;
	struct xkb *xkb;

	keyboard = malloc(sizeof(*keyboard));
	if (!keyboard)
		goto error0;

	xkb = &keyboard->xkb;
	if (!(xkb->context = xkb_context_new(0))) {
		ERROR("Could not create XKB context\n");
		goto error1;
	}

	if (!(xkb->keymap.map = xkb_keymap_new_from_names(xkb->context, names, 0))) {
		ERROR("Could not create XKB keymap\n");
		goto error2;
	}

	if (!(xkb->state = xkb_state_new(xkb->keymap.map))) {
		ERROR("Could not create XKB state\n");
		goto error3;
	}

	if (!update_keymap(xkb)) {
		ERROR("Could not update XKB keymap\n");
		goto error4;
	}

	if (!input_focus_initialize(&keyboard->focus, &keyboard->focus_handler))
		goto error4;

	keyboard->modifier_state = (struct keyboard_modifier_state){0};
	keyboard->modifiers = 0;
	keyboard->focus_handler.enter = &enter;
	keyboard->focus_handler.leave = &leave;
	keyboard->client_handler.key = &client_handle_key;
	keyboard->client_handler.modifiers = &client_handle_modifiers;
	wl_array_init(&keyboard->client_keys);
	wl_array_init(&keyboard->keys);
	wl_list_init(&keyboard->handlers);
	wl_list_insert(&keyboard->handlers, &keyboard->client_handler.link);

	return keyboard;

error4:
	xkb_state_unref(keyboard->xkb.state);
error3:
	xkb_keymap_unref(keyboard->xkb.keymap.map);
error2:
	xkb_context_unref(keyboard->xkb.context);
error1:
	free(keyboard);
error0:
	return false;
}

void
keyboard_destroy(struct keyboard *keyboard)
{
	wl_array_release(&keyboard->client_keys);
	wl_array_release(&keyboard->keys);
	input_focus_finalize(&keyboard->focus);
	munmap(keyboard->xkb.keymap.area, keyboard->xkb.keymap.size);
	close(keyboard->xkb.keymap.fd);
	xkb_state_unref(keyboard->xkb.state);
	xkb_keymap_unref(keyboard->xkb.keymap.map);
	xkb_context_unref(keyboard->xkb.context);
	free(keyboard);
}

bool
keyboard_reset(struct keyboard *keyboard)
{
	struct key *key;
	uint32_t time = get_time();
	struct xkb_state *state;

	wl_array_for_each (key, &keyboard->keys) {
		if (key->handler) {
			key->press.serial = wl_display_next_serial(hmc.display);
			key->handler->key(keyboard, time, key, WL_KEYBOARD_KEY_STATE_RELEASED);
		}
	}

	assert(keyboard->client_keys.size == 0);
	keyboard->keys.size = 0;
	keyboard->modifier_state = (struct keyboard_modifier_state){0};
	keyboard->modifiers = 0;

	if (!(state = xkb_state_new(keyboard->xkb.keymap.map))) {
		ERROR("Failed to allocate new XKB state\n");
		return false;
	}

	xkb_state_unref(keyboard->xkb.state);
	keyboard->xkb.state = state;

	return true;
}

void
keyboard_set_focus(struct keyboard *keyboard, struct compositor_view *view)
{
	input_focus_set(&keyboard->focus, view);
}

static const struct wl_keyboard_interface keyboard_impl = {
	.release = destroy_resource,
};

static void
unbind(struct wl_resource *resource)
{
	struct keyboard *keyboard = wl_resource_get_user_data(resource);
	input_focus_remove_resource(&keyboard->focus, resource);
}

struct wl_resource *
keyboard_bind(struct keyboard *keyboard, struct wl_client *client, uint32_t version, uint32_t id)
{
	struct wl_resource *client_resource;

	client_resource = wl_resource_create(client, &wl_keyboard_interface, version, id);
	if (!client_resource)
		return NULL;
	wl_resource_set_implementation(client_resource, &keyboard_impl, keyboard, &unbind);

	wl_keyboard_send_keymap(client_resource, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, keyboard->xkb.keymap.fd, keyboard->xkb.keymap.size - 1);

	input_focus_add_resource(&keyboard->focus, client_resource);

	if (version >= 4)
		wl_keyboard_send_repeat_info(client_resource, repeat_rate, repeat_delay);

	return client_resource;
}

void
keyboard_handle_key(struct keyboard *keyboard, uint32_t time, uint32_t value, uint32_t state)
{
	struct key *key;
	struct keyboard_modifier_state modifier_state;
	enum xkb_key_direction direction;
	struct xkb *xkb = &keyboard->xkb;
	struct keyboard_handler *handler;
	uint32_t serial;

	serial = wl_display_next_serial(hmc.display);

	wl_array_for_each (key, &keyboard->keys) {
		if (key->press.value == value) {
			/* Ignore repeat events. */
			if (state == WL_KEYBOARD_KEY_STATE_PRESSED)
				return;

			if (key->handler) {
				key->press.serial = serial;
				key->handler->key(keyboard, time, key, state);
			}

			array_remove(&keyboard->keys, key, sizeof(*key));
			goto update_xkb_state;
		}
	}

	if (state == WL_KEYBOARD_KEY_STATE_RELEASED)
		return;

	if (!(key = wl_array_add(&keyboard->keys, sizeof(*key))))
		goto update_xkb_state;

	key->press.value = value;
	key->press.serial = serial;
	key->handler = NULL;

	wl_list_for_each (handler, &keyboard->handlers, link) {
		if (handler->key && handler->key(keyboard, time, key, state)) {
			key->handler = handler;
			break;
		}
	}

	/* Update XKB state. */
update_xkb_state:
	direction = state == WL_KEYBOARD_KEY_STATE_PRESSED ? XKB_KEY_DOWN : XKB_KEY_UP;
	xkb_state_update_key(xkb->state, XKB_KEY(value), direction);

	modifier_state.depressed = xkb_state_serialize_mods(xkb->state, XKB_STATE_DEPRESSED);
	modifier_state.latched = xkb_state_serialize_mods(xkb->state, XKB_STATE_LATCHED);
	modifier_state.locked = xkb_state_serialize_mods(xkb->state, XKB_STATE_LOCKED);
	modifier_state.group = xkb_state_serialize_layout(xkb->state, XKB_STATE_LAYOUT_EFFECTIVE);

	if (modifier_state.depressed != keyboard->modifier_state.depressed
	 || modifier_state.latched != keyboard->modifier_state.latched
	 || modifier_state.locked != keyboard->modifier_state.locked
	 || modifier_state.group != keyboard->modifier_state.group)
	{
		uint32_t mods_active = modifier_state.depressed | modifier_state.latched;

		/* Update keyboard modifier state. */
		keyboard->modifier_state = modifier_state;
		keyboard->modifiers = 0;
		if (mods_active & (1 << keyboard->xkb.indices.ctrl))
			keyboard->modifiers |= HMC_MOD_CTRL;
		if (mods_active & (1 << keyboard->xkb.indices.alt))
			keyboard->modifiers |= HMC_MOD_ALT;
		if (mods_active & (1 << keyboard->xkb.indices.super))
			keyboard->modifiers |= HMC_MOD_LOGO;
		if (mods_active & (1 << keyboard->xkb.indices.shift))
			keyboard->modifiers |= HMC_MOD_SHIFT;

		/* Run any modifier handlers. */
		wl_list_for_each (handler, &keyboard->handlers, link) {
			if (handler->modifiers)
				handler->modifiers(keyboard, &modifier_state);
		}
	}
}
