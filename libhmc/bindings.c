#include "hmc.h"
#include "bindings.h"
#include "internal.h"
#include "keyboard.h"
#include "pointer.h"
#include "seat.h"
#include "util.h"

#include <errno.h>
#include <stdlib.h>
#include <wayland-util.h>
#include <xkbcommon/xkbcommon.h>

struct binding {
	uint32_t value;
	uint32_t modifiers;
	hmc_binding_handler handler;
	void *data;
	struct wl_list link;
};

static bool handle_key(struct keyboard *keyboard, uint32_t time, struct key *key, uint32_t state);

static struct keyboard_handler key_binding_handler = {
	.key = handle_key,
};

static bool handle_button(struct pointer_handler *handler, uint32_t time, struct button *button, uint32_t state);

static struct pointer_handler button_binding_handler = {
	.button = handle_button,
};

/* each binding has its own allocation: a held key keeps a pointer to its
 * binding until release, so cleared bindings stay around, dead, until exit */
static struct wl_list key_bindings, button_bindings, dead_bindings;

const struct hmc_bindings hmc_bindings = {
	.keyboard_handler = &key_binding_handler,
	.pointer_handler = &button_binding_handler,
};

static struct binding *
find_binding(struct wl_list *bindings, uint32_t modifiers, uint32_t value)
{
	struct binding *binding;

	wl_list_for_each (binding, bindings, link) {
		if (binding->value == value && (binding->modifiers == modifiers || binding->modifiers == HMC_MOD_ANY))
			return binding;
	}

	return NULL;
}

static struct binding *
find_key_binding(uint32_t modifiers, uint32_t key)
{
	struct binding *binding;
	struct xkb *xkb = &hmc.seat->keyboard->xkb;
	xkb_keysym_t keysym;

	keysym = xkb_state_key_get_one_sym(xkb->state, XKB_KEY(key));
	binding = find_binding(&key_bindings, modifiers, keysym);

	if (binding)
		return binding;

	xkb_layout_index_t layout;
	const xkb_keysym_t *keysyms;

	layout = xkb_state_key_get_layout(xkb->state, XKB_KEY(key));
	xkb_keymap_key_get_syms_by_level(xkb->keymap.map, XKB_KEY(key), layout, 0, &keysyms);

	if (!keysyms)
		return NULL;

	binding = find_binding(&key_bindings, modifiers, keysyms[0]);

	return binding;
}

static struct binding *
find_button_binding(uint32_t modifiers, uint32_t value)
{
	return find_binding(&button_bindings, modifiers, value);
}

static bool
handle_binding(uint32_t time, struct press *press, uint32_t state, struct binding *(*find_binding)(uint32_t, uint32_t))
{
	struct binding *binding;

	if (state) {
		binding = find_binding(hmc.seat->keyboard->modifiers, press->value);

		if (!binding)
			return false;

		press->data = binding;
	} else {
		binding = press->data;
		if (!binding || !binding->handler)
			return true;
	}

	binding->handler(binding->data, time, binding->value, state);

	return true;
}

bool
handle_key(struct keyboard *keyboard, uint32_t time, struct key *key, uint32_t state)
{
	return handle_binding(time, &key->press, state, &find_key_binding);
}

bool
handle_button(struct pointer_handler *handler, uint32_t time, struct button *button, uint32_t state)
{
	return handle_binding(time, &button->press, state, &find_button_binding);
}

bool
bindings_initialize(void)
{
	wl_list_init(&key_bindings);
	wl_list_init(&button_bindings);
	wl_list_init(&dead_bindings);

	return true;
}

void
bindings_finalize(void)
{
	struct binding *binding, *tmp;

	hmc_clear_bindings();
	wl_list_for_each_safe (binding, tmp, &dead_bindings, link)
		free(binding);
}

EXPORT void
hmc_clear_bindings(void)
{
	struct binding *binding;

	wl_list_for_each (binding, &key_bindings, link)
		binding->handler = NULL;
	wl_list_for_each (binding, &button_bindings, link)
		binding->handler = NULL;
	wl_list_insert_list(&dead_bindings, &key_bindings);
	wl_list_insert_list(&dead_bindings, &button_bindings);
	wl_list_init(&key_bindings);
	wl_list_init(&button_bindings);
}

EXPORT int
hmc_add_binding(enum hmc_binding_type type, uint32_t modifiers, uint32_t value, hmc_binding_handler handler, void *data)
{
	struct binding *binding;
	struct wl_list *bindings;

	switch (type) {
	case HMC_BINDING_KEY:
		bindings = &key_bindings;
		break;
	case HMC_BINDING_BUTTON:
		bindings = &button_bindings;
		break;
	default:
		return -EINVAL;
	}

	if (!(binding = malloc(sizeof(*binding))))
		return -ENOMEM;

	binding->value = value;
	binding->modifiers = modifiers;
	binding->handler = handler;
	binding->data = data;
	wl_list_insert(bindings->prev, &binding->link);

	return 0;
}
